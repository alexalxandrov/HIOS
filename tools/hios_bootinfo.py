#!/usr/bin/env python3
"""Host-side metadata decoder for seL4 17.0.0 classic x86_64 BootInfo.

This is not a live root-task implementation. It does not authenticate the boot
chain, inspect actual CNode objects/rights, or authorize capability delegation.
The offsets are pinned to seL4 commit
62e345c240a15671484530b4e6e069ce266c28d7 (x86_64, non-MCS).
The pinned kernel config.cmake default for KernelMaxNumBootinfoUntypedCaps is
230; a different build must supply a separately reviewed profile.
"""
from __future__ import annotations

from dataclasses import dataclass
import struct
from typing import Final

WORD_BITS: Final = 64
WORD_BYTES: Final = 8
PAGE_BITS: Final = 12
PAGE_BYTES: Final = 1 << PAGE_BITS
INITIAL_CAP_SLOTS: Final = 16
MIN_ROOT_CNODE_SIZE_BITS: Final = 7
MAX_ROOT_CNODE_SIZE_BITS: Final = 26
MIN_UNTYPED_BITS: Final = 4
MAX_UNTYPED_BITS: Final = 47
DEFAULT_MAX_UNTYPED_CAPS: Final = 230

# Offsets in the non-MCS seL4_BootInfo layout (all members are 64-bit words).
BOOTINFO_UNTYPED_LIST_OFFSET: Final = 168
SLOT_REGION_OFFSETS: Final = {
    "empty": 40,
    "shared_frames": 56,
    "user_image_frames": 72,
    "user_image_paging": 88,
    "io_space_caps": 104,
    "extra_bi_pages": 120,
}
INIT_CNODE_SIZE_BITS_OFFSET: Final = 136
INIT_THREAD_DOMAIN_OFFSET: Final = 144
UNTYPED_REGION_OFFSET: Final = 152

BOOTINFO_ID_PADDING: Final = 0
BOOTINFO_ID_X86_VBE: Final = 1
BOOTINFO_ID_X86_MBMMAP: Final = 2
BOOTINFO_ID_X86_ACPI_RSDP: Final = 3
BOOTINFO_ID_X86_FRAMEBUFFER: Final = 4
BOOTINFO_ID_X86_TSC_FREQ: Final = 5
SEL4_MULTIBOOT_MAX_MMAP_ENTRIES: Final = 50
X86_MMAP_ENTRY_BYTES: Final = 24
X86_MMAP_ENTRY_SIZE_FIELD: Final = 20
X86_MMAP_ARRAY_BYTES: Final = SEL4_MULTIBOOT_MAX_MMAP_ENTRIES * X86_MMAP_ENTRY_BYTES
_SINGLETON_CHUNK_IDS: Final = frozenset({
    BOOTINFO_ID_X86_VBE,
    BOOTINFO_ID_X86_MBMMAP,
    BOOTINFO_ID_X86_ACPI_RSDP,
    BOOTINFO_ID_X86_FRAMEBUFFER,
    BOOTINFO_ID_X86_TSC_FREQ,
})

_U64 = struct.Struct("<Q")
_TWO_U64 = struct.Struct("<QQ")
_UNTYPED_DESC = struct.Struct("<QBB6s")
_BOOTINFO_HEADER = struct.Struct("<QQ")


class BootInfoError(ValueError):
    """Input violates the pinned seL4 17.0.0 x86_64 BootInfo contract."""


@dataclass(frozen=True, slots=True)
class SlotRegion:
    """Half-open CNode slot interval [start, end)."""
    start: int
    end: int

    @property
    def count(self) -> int:
        return self.end - self.start


@dataclass(frozen=True, slots=True)
class UntypedDescriptor:
    physical_base: int
    size_bits: int
    is_device: bool

    @property
    def size_bytes(self) -> int:
        return 1 << self.size_bits


@dataclass(frozen=True, slots=True)
class ExtraBootInfoChunk:
    chunk_id: int
    length: int
    payload: bytes


@dataclass(frozen=True, slots=True)
class X86MemoryMapEntry:
    """One fixed-size Multiboot memory-map entry copied into seL4 BootInfo."""

    entry_size: int
    physical_base: int
    length_bytes: int
    memory_type: int

    @property
    def is_ram(self) -> bool:
        return self.memory_type == 1


@dataclass(frozen=True, slots=True)
class BootInfoProfile:
    """Build-specific constants not encoded in the BootInfo structure."""
    max_untyped_caps: int = DEFAULT_MAX_UNTYPED_CAPS
    page_bits: int = PAGE_BITS
    min_root_cnode_size_bits: int = MIN_ROOT_CNODE_SIZE_BITS
    max_root_cnode_size_bits: int = MAX_ROOT_CNODE_SIZE_BITS
    mcs: bool = False

    def __post_init__(self) -> None:
        if self.mcs:
            raise ValueError("MCS layout is not supported by this classic X64 decoder")
        if isinstance(self.max_untyped_caps, bool) or not isinstance(self.max_untyped_caps, int):
            raise ValueError("max_untyped_caps must be an integer")
        if self.max_untyped_caps <= 0:
            raise ValueError("max_untyped_caps must be positive")
        if self.page_bits != PAGE_BITS:
            raise ValueError("this pinned X64 profile requires 4 KiB pages")
        if not 1 <= self.min_root_cnode_size_bits <= self.max_root_cnode_size_bits < WORD_BITS:
            raise ValueError("invalid root CNode size-bit limits")

    @property
    def page_bytes(self) -> int:
        return 1 << self.page_bits

    @property
    def bootinfo_struct_bytes(self) -> int:
        return BOOTINFO_UNTYPED_LIST_OFFSET + self.max_untyped_caps * _UNTYPED_DESC.size


DEFAULT_PROFILE: Final = BootInfoProfile()


@dataclass(frozen=True, slots=True)
class BootInfo:
    extra_len: int
    node_id: int
    num_nodes: int
    num_iopt_levels_raw: int
    ipc_buffer: int
    init_thread_cnode_size_bits: int
    init_thread_domain: int
    slot_regions: tuple[tuple[str, SlotRegion], ...]
    untyped_descriptors: tuple[UntypedDescriptor, ...]
    extra_chunks: tuple[ExtraBootInfoChunk, ...]
    memory_map_entries: tuple[X86MemoryMapEntry, ...]

    @property
    def cnode_slot_count(self) -> int:
        return 1 << self.init_thread_cnode_size_bits

    def region(self, name: str) -> SlotRegion:
        for region_name, region in self.slot_regions:
            if region_name == name:
                return region
        raise KeyError(name)


def _read_u64(view: memoryview, offset: int, label: str) -> int:
    if offset < 0 or offset + WORD_BYTES > len(view):
        raise BootInfoError(f"{label}: field lies outside the supplied BootInfo frame")
    return _U64.unpack_from(view, offset)[0]


def _read_region(view: memoryview, offset: int, label: str) -> SlotRegion:
    start, end = _TWO_U64.unpack_from(view, offset)
    if start > end:
        raise BootInfoError(f"{label}: slot region starts after it ends")
    return SlotRegion(start, end)


def _parse_extra_chunks(extra_len: int, extra_data: bytes | bytearray | memoryview,
                        mapped_capacity: int) -> tuple[ExtraBootInfoChunk, ...]:
    view = memoryview(extra_data).cast("B")
    if extra_len > mapped_capacity:
        raise BootInfoError("extraLen exceeds the mapped extra BootInfo capacity")
    if extra_len > len(view):
        raise BootInfoError("extraLen exceeds the supplied extra BootInfo bytes")
    if len(view) > mapped_capacity:
        raise BootInfoError("supplied extra BootInfo buffer exceeds its mapped capacity")

    chunks: list[ExtraBootInfoChunk] = []
    seen_singletons: set[int] = set()
    offset = 0
    while offset < extra_len:
        remaining = extra_len - offset
        if remaining < _BOOTINFO_HEADER.size:
            raise BootInfoError("extra BootInfo ends with a truncated chunk header")
        chunk_id, chunk_length = _BOOTINFO_HEADER.unpack_from(view, offset)
        if chunk_length < _BOOTINFO_HEADER.size:
            raise BootInfoError(f"extra BootInfo chunk {chunk_id}: length is smaller than its header")
        if chunk_length > remaining:
            raise BootInfoError(f"extra BootInfo chunk {chunk_id}: length exceeds extraLen")
        if chunk_id in _SINGLETON_CHUNK_IDS:
            if chunk_id in seen_singletons:
                raise BootInfoError(f"duplicate singleton extra BootInfo chunk ID {chunk_id}")
            seen_singletons.add(chunk_id)
        payload_start = offset + _BOOTINFO_HEADER.size
        payload_end = offset + chunk_length
        chunks.append(ExtraBootInfoChunk(
            chunk_id=chunk_id,
            length=chunk_length,
            payload=bytes(view[payload_start:payload_end]),
        ))
        offset = payload_end
    return tuple(chunks)


def parse_x86_memory_map_chunk(chunk: ExtraBootInfoChunk) -> tuple[X86MemoryMapEntry, ...]:
    """Decode the pinned x86 MBMMAP chunk payload.

    In seL4 17.0.0 the payload begins with a uint32 byte length followed by
    a fixed array of 50 packed 24-byte Multiboot entries. The length counts
    bytes, not records. The kernel copies at most 50 entries and uses fixed
    24-byte strides, so this decoder rejects partial records and entry-size
    values other than the standard 20 bytes following the size field.
    """
    if chunk.chunk_id != BOOTINFO_ID_X86_MBMMAP:
        raise BootInfoError("memory-map parser received a non-MBMMAP chunk")
    payload = memoryview(chunk.payload).cast("B")
    if len(payload) < 4:
        raise BootInfoError("x86 MBMMAP chunk is missing its byte-length field")
    mmap_length = struct.unpack_from("<I", payload, 0)[0]
    if mmap_length > X86_MMAP_ARRAY_BYTES:
        raise BootInfoError("x86 MBMMAP byte length exceeds the pinned 50-entry array")
    if mmap_length % X86_MMAP_ENTRY_BYTES:
        raise BootInfoError("x86 MBMMAP byte length is not a whole number of 24-byte entries")
    if 4 + mmap_length > len(payload):
        raise BootInfoError("x86 MBMMAP byte length exceeds the supplied chunk payload")

    entries: list[X86MemoryMapEntry] = []
    address_limit = 1 << WORD_BITS
    for offset in range(4, 4 + mmap_length, X86_MMAP_ENTRY_BYTES):
        entry_size, base, length, memory_type = struct.unpack_from("<IQQI", payload, offset)
        if entry_size != X86_MMAP_ENTRY_SIZE_FIELD:
            raise BootInfoError("x86 MBMMAP entry size is not the supported 20-byte payload")
        if base > address_limit - length:
            raise BootInfoError("x86 MBMMAP physical range wraps the 64-bit address space")
        entries.append(X86MemoryMapEntry(entry_size, base, length, memory_type))
    return tuple(entries)


def parse_bootinfo(
    frame: bytes | bytearray | memoryview,
    extra_data: bytes | bytearray | memoryview = b"",
    *,
    profile: BootInfoProfile = DEFAULT_PROFILE,
    expected_cnode_size_bits: int | None = None,
) -> BootInfo:
    """Decode one complete BootInfo frame and its mapped x86 extra-data area.

    The base frame must be exactly one 4 KiB page. extra_data holds the bytes
    mapped through BootInfo.extraBIPages; it may include page padding after
    extraLen. No physical address is dereferenced and no capability is granted.

    This decoder validates metadata consistency only. A real initial task must
    separately verify actual CNode slot contents, object types and rights.
    """
    view = memoryview(frame).cast("B")
    if len(view) != profile.page_bytes:
        raise BootInfoError(f"BootInfo frame must be exactly {profile.page_bytes} bytes")
    if profile.bootinfo_struct_bytes > profile.page_bytes:
        raise BootInfoError("configured BootInfo descriptor array does not fit in one frame")

    extra_len = _read_u64(view, 0, "extraLen")
    node_id = _read_u64(view, 8, "nodeID")
    num_nodes = _read_u64(view, 16, "numNodes")
    num_iopt_levels = _read_u64(view, 24, "numIOPTLevels")
    ipc_buffer = _read_u64(view, 32, "ipcBuffer")
    if num_nodes == 0 or node_id >= num_nodes:
        raise BootInfoError("nodeID/numNodes relationship is invalid")
    if ipc_buffer == 0 or ipc_buffer % profile.page_bytes:
        raise BootInfoError("initial IPC buffer pointer is null or not page-aligned")

    regions = tuple(
        (name, _read_region(view, offset, name))
        for name, offset in SLOT_REGION_OFFSETS.items()
    )
    cnode_bits = _read_u64(view, INIT_CNODE_SIZE_BITS_OFFSET, "initThreadCNodeSizeBits")
    init_domain = _read_u64(view, INIT_THREAD_DOMAIN_OFFSET, "initThreadDomain")
    untyped_region = _read_region(view, UNTYPED_REGION_OFFSET, "untyped")
    regions += (("untyped", untyped_region),)

    if not profile.min_root_cnode_size_bits <= cnode_bits <= profile.max_root_cnode_size_bits:
        raise BootInfoError("CNode size bits are outside the pinned x86_64 limits")
    if expected_cnode_size_bits is not None and cnode_bits != expected_cnode_size_bits:
        raise BootInfoError("root CNode size bits do not match the expected build value")

    cnode_slots = 1 << cnode_bits
    for name, region in regions:
        if region.end > cnode_slots:
            raise BootInfoError(f"{name}: slot region exceeds root CNode capacity")
        if region.count and region.start < INITIAL_CAP_SLOTS:
            raise BootInfoError(f"{name}: variable region overlaps fixed initial capability slots")
    if dict(regions)["empty"].end != cnode_slots:
        raise BootInfoError("empty slot region must end at root CNode capacity")

    descriptor_count = untyped_region.count
    if descriptor_count > profile.max_untyped_caps:
        raise BootInfoError("untyped slot count exceeds BootInfo descriptor capacity")

    nonempty = sorted(
        ((region.start, region.end, name) for name, region in regions if region.count),
        key=lambda item: (item[0], item[1]),
    )
    for previous, current in zip(nonempty, nonempty[1:]):
        if current[0] < previous[1]:
            raise BootInfoError(f"slot regions overlap: {previous[2]} and {current[2]}")

    descriptors: list[UntypedDescriptor] = []
    physical_ranges: list[tuple[int, int, int]] = []
    offset = BOOTINFO_UNTYPED_LIST_OFFSET
    address_limit = 1 << WORD_BITS
    for index in range(descriptor_count):
        paddr, size_bits, is_device, padding = _UNTYPED_DESC.unpack_from(view, offset)
        if padding != b"\x00" * 6:
            raise BootInfoError(f"untyped descriptor {index}: padding is not zero")
        if not MIN_UNTYPED_BITS <= size_bits <= MAX_UNTYPED_BITS:
            raise BootInfoError(f"untyped descriptor {index}: sizeBits is outside x86_64 limits")
        if is_device not in (0, 1):
            raise BootInfoError(f"untyped descriptor {index}: isDevice is not boolean")
        size_bytes = 1 << size_bits
        if paddr % size_bytes:
            raise BootInfoError(f"untyped descriptor {index}: physical base is not size-aligned")
        if paddr > address_limit - size_bytes:
            raise BootInfoError(f"untyped descriptor {index}: physical range wraps 64-bit address space")
        physical_ranges.append((paddr, paddr + size_bytes, index))
        descriptors.append(UntypedDescriptor(paddr, size_bits, bool(is_device)))
        offset += _UNTYPED_DESC.size

    physical_ranges.sort()
    for previous, current in zip(physical_ranges, physical_ranges[1:]):
        if current[0] < previous[1]:
            raise BootInfoError(
                f"untyped descriptors {previous[2]} and {current[2]} overlap physically"
            )

    extra_capacity = dict(regions)["extra_bi_pages"].count * profile.page_bytes
    chunks = _parse_extra_chunks(extra_len, extra_data, extra_capacity)
    mmap_chunks = [chunk for chunk in chunks if chunk.chunk_id == BOOTINFO_ID_X86_MBMMAP]
    memory_map_entries = parse_x86_memory_map_chunk(mmap_chunks[0]) if mmap_chunks else ()
    return BootInfo(
        extra_len=extra_len,
        node_id=node_id,
        num_nodes=num_nodes,
        num_iopt_levels_raw=num_iopt_levels,
        ipc_buffer=ipc_buffer,
        init_thread_cnode_size_bits=cnode_bits,
        init_thread_domain=init_domain,
        slot_regions=regions,
        untyped_descriptors=tuple(descriptors),
        extra_chunks=chunks,
        memory_map_entries=memory_map_entries,
    )
