"""Semantic parent-chain comparison for rigs with helper/twist bones.

Only explicit semantic aliases are compared. Unmapped intermediate helper bones
are skipped while walking toward the nearest mapped ancestor.
"""
from __future__ import annotations


def nearest_semantic_parent(parent_name: str | None,
                            parent_by_name: dict[str, str | None],
                            reverse_aliases: dict[str, str]) -> str | None:
    current = parent_name
    visited: set[str] = set()
    while current is not None:
        if current in visited:
            raise ValueError(f"parent cycle detected at {current}")
        visited.add(current)
        semantic = reverse_aliases.get(current)
        if semantic is not None:
            return semantic
        current = parent_by_name.get(current)
    return None


def compare_semantic_parents(target_parent: str | None,
                             target_parent_by_name: dict[str, str | None],
                             mhr_parent: str | None,
                             mhr_parent_by_name: dict[str, str | None],
                             reverse_aliases: dict[str, str]) -> tuple[str, str | None]:
    target_semantic = nearest_semantic_parent(
        target_parent, target_parent_by_name, reverse_aliases
    )
    mhr_semantic = nearest_semantic_parent(
        mhr_parent, mhr_parent_by_name, reverse_aliases
    )
    if target_semantic is None or mhr_semantic is None:
        return "UNRESOLVED", target_semantic
    return ("MATCH" if target_semantic == mhr_semantic else "MISMATCH",
            mhr_semantic)
