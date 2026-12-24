#!/usr/bin/env python3
"""Non-mutating inventory and candidate ranking for pinned seL4 untyped caps.

This module does not allocate, retype, copy, mint, revoke or delegate
capabilities. It only maps BootInfo.untyped descriptors to their initial CNode
slots and ranks non-device RAM descriptors by declared size. A candidate is
not proof that a requested kernel object can be created: object-specific size,
alignment, free-index state and the exact pinned seL4 API must be checked by a
later, separately reviewed allocator implementation.
"""
from __future__ import annotations

from dataclasses import dataclass
from typing import Final

from tools.hios_bootinfo import (
    MAX_UNTYPED_BITS,
    MIN_UNTYPED_BITS,
    INITIAL_CAP_SLOTS,
    MIN_ROOT_CNODE_SIZE_BITS,
    MAX_ROOT_CNODE_SIZE_BITS,
    BootInfo,
    UntypedDescriptor,
)


@dataclass(frozen=True, slots=True)
class UntypedRecord:
    """One descriptor paired with its corresponding initial CNode slot."""

    slot: int
    physical_base: int
    size_bits: int
    is_device: bool

    @property
    def size_bytes(self) -> int:
        return 1 << self.size_bits

    @property
    def kind(self) -> str:
        return "device" if self.is_device else "ram"

    @property
    def eligible_for_ram_allocation(self) -> bool:
        """Policy classification only; never true for device untypeds."""
        return not self.is_device


MIN_OBJECT_SIZE_BITS: Final = MIN_UNTYPED_BITS
MAX_OBJECT_SIZE_BITS: Final = MAX_UNTYPED_BITS
_ADDRESS_LIMIT: Final = 1 << 64


def _validate_physical_range(physical_base: int, size_bits: int, label: str) -> None:
    if isinstance(physical_base, bool) or not isinstance(physical_base, int):
        raise ValueError(f"{label}: physical base must be an integer")
    size_bytes = 1 << size_bits
    if physical_base < 0 or physical_base % size_bytes:
        raise ValueError(f"{label}: physical base is negative or misaligned")
    if physical_base > _ADDRESS_LIMIT - size_bytes:
        raise ValueError(f"{label}: physical range wraps the 64-bit address space")


def build_untyped_inventory(bootinfo: BootInfo) -> tuple[UntypedRecord, ...]:
    """Pair each BootInfo untyped descriptor with slot start + descriptor index.

    The pinned seL4 17.0.0 contract stores descriptors in the same order as
    capabilities in the half-open BootInfo.untyped slot range. This function
    refuses inconsistent synthetic or future BootInfo objects rather than
    silently truncating or inventing slots.
    """
    cnode_bits = bootinfo.init_thread_cnode_size_bits
    if (
        isinstance(cnode_bits, bool)
        or not isinstance(cnode_bits, int)
        or not MIN_ROOT_CNODE_SIZE_BITS <= cnode_bits <= MAX_ROOT_CNODE_SIZE_BITS
    ):
        raise ValueError("root CNode size bits are invalid")
    cnode_slot_count = 1 << cnode_bits

    region = bootinfo.region("untyped")
    if (
        isinstance(region.start, bool)
        or isinstance(region.end, bool)
        or not isinstance(region.start, int)
        or not isinstance(region.end, int)
        or region.start < 0
        or region.end < region.start
    ):
        raise ValueError("untyped slot region is invalid")
    if region.end > cnode_slot_count:
        raise ValueError("untyped slot region exceeds root CNode capacity")
    if region.count and region.start < INITIAL_CAP_SLOTS:
        raise ValueError("untyped slot region overlaps fixed initial capability slots")
    if region.count != len(bootinfo.untyped_descriptors):
        raise ValueError("untyped slot count does not match descriptor count")

    records: list[UntypedRecord] = []
    physical_ranges: list[tuple[int, int, int]] = []
    for index, descriptor in enumerate(bootinfo.untyped_descriptors):
        if not isinstance(descriptor, UntypedDescriptor):
            raise ValueError(f"untyped descriptor {index} has an unsupported type")
        if isinstance(descriptor.size_bits, bool) or not isinstance(descriptor.size_bits, int) or not (
            MIN_UNTYPED_BITS <= descriptor.size_bits <= MAX_UNTYPED_BITS
        ):
            raise ValueError(f"untyped descriptor {index} has invalid sizeBits")
        if not isinstance(descriptor.is_device, bool):
            raise ValueError(f"untyped descriptor {index} has invalid isDevice flag")
        _validate_physical_range(
            descriptor.physical_base, descriptor.size_bits, f"untyped descriptor {index}"
        )
        size_bytes = 1 << descriptor.size_bits
        physical_ranges.append(
            (descriptor.physical_base, descriptor.physical_base + size_bytes, index)
        )
        records.append(
            UntypedRecord(
                slot=region.start + index,
                physical_base=descriptor.physical_base,
                size_bits=descriptor.size_bits,
                is_device=descriptor.is_device,
            )
        )

    physical_ranges.sort()
    for previous, current in zip(physical_ranges, physical_ranges[1:]):
        if current[0] < previous[1]:
            raise ValueError(
                f"untyped descriptors {previous[2]} and {current[2]} overlap physically"
            )
    return tuple(records)


def rank_ram_candidates(
    inventory: tuple[UntypedRecord, ...],
    object_size_bits: int,
) -> tuple[UntypedRecord, ...]:
    """Return size-sufficient RAM candidates, smallest first, without mutation.

    Device untyped caps are always excluded. This ranking does not inspect or
    update seL4 Untyped freeIndex state and does not guarantee that any
    object-specific retype operation will succeed.
    """
    if isinstance(object_size_bits, bool) or not isinstance(object_size_bits, int):
        raise ValueError("object_size_bits must be an integer")
    if not MIN_OBJECT_SIZE_BITS <= object_size_bits <= MAX_OBJECT_SIZE_BITS:
        raise ValueError("object_size_bits is outside the pinned X64 untyped limits")

    seen_slots: set[int] = set()
    physical_ranges: list[tuple[int, int, int]] = []
    candidates: list[UntypedRecord] = []
    for index, record in enumerate(inventory):
        if not isinstance(record, UntypedRecord):
            raise ValueError(f"inventory entry {index} has an unsupported type")
        if isinstance(record.slot, bool) or not isinstance(record.slot, int) or record.slot < 0:
            raise ValueError(f"inventory entry {index} has an invalid CNode slot")
        if record.slot in seen_slots:
            raise ValueError(f"inventory contains duplicate CNode slot {record.slot}")
        seen_slots.add(record.slot)
        if isinstance(record.size_bits, bool) or not isinstance(record.size_bits, int) or not (
            MIN_UNTYPED_BITS <= record.size_bits <= MAX_UNTYPED_BITS
        ):
            raise ValueError(f"inventory entry {index} has invalid sizeBits")
        if not isinstance(record.is_device, bool):
            raise ValueError(f"inventory entry {index} has invalid isDevice flag")
        _validate_physical_range(
            record.physical_base, record.size_bits, f"inventory entry {index}"
        )
        size_bytes = 1 << record.size_bits
        physical_ranges.append(
            (record.physical_base, record.physical_base + size_bytes, index)
        )
        if record.eligible_for_ram_allocation and record.size_bits >= object_size_bits:
            candidates.append(record)

    physical_ranges.sort()
    for previous, current in zip(physical_ranges, physical_ranges[1:]):
        if current[0] < previous[1]:
            raise ValueError(
                f"inventory entries {previous[2]} and {current[2]} overlap physically"
            )
    return tuple(
        sorted(candidates, key=lambda item: (item.size_bits, item.physical_base, item.slot))
    )
