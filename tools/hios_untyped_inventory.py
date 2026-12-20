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


def build_untyped_inventory(bootinfo: BootInfo) -> tuple[UntypedRecord, ...]:
    """Pair each BootInfo untyped descriptor with slot start + descriptor index.

    The pinned seL4 17.0.0 contract stores descriptors in the same order as
    capabilities in the half-open BootInfo.untyped slot range. This function
    refuses inconsistent synthetic or future BootInfo objects rather than
    silently truncating or inventing slots.
    """
    region = bootinfo.region("untyped")
    if region.end < region.start:
        raise ValueError("untyped slot region is inverted")
    if region.count != len(bootinfo.untyped_descriptors):
        raise ValueError("untyped slot count does not match descriptor count")

    records: list[UntypedRecord] = []
    for index, descriptor in enumerate(bootinfo.untyped_descriptors):
        if not isinstance(descriptor, UntypedDescriptor):
            raise ValueError(f"untyped descriptor {index} has an unsupported type")
        if isinstance(descriptor.size_bits, bool) or not (
            MIN_UNTYPED_BITS <= descriptor.size_bits <= MAX_UNTYPED_BITS
        ):
            raise ValueError(f"untyped descriptor {index} has invalid sizeBits")
        if not isinstance(descriptor.is_device, bool):
            raise ValueError(f"untyped descriptor {index} has invalid isDevice flag")
        records.append(
            UntypedRecord(
                slot=region.start + index,
                physical_base=descriptor.physical_base,
                size_bits=descriptor.size_bits,
                is_device=descriptor.is_device,
            )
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

    candidates = [
        record
        for record in inventory
        if record.eligible_for_ram_allocation and record.size_bits >= object_size_bits
    ]
    return tuple(sorted(candidates, key=lambda item: (item.size_bits, item.physical_base, item.slot)))
