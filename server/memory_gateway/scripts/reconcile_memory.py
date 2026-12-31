#!/usr/bin/env python3
"""Run a bounded, cursor-paginated PostgreSQL -> Qdrant reconciliation sweep.

The gateway recomputes embeddings and appends repair events to its durable
outbox. This client never writes to Qdrant directly.
"""
from __future__ import annotations

import argparse
import json
import os
import sys
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen


def post_batch(base_url: str, token: str, payload: dict) -> dict:
    request = Request(
        f"{base_url.rstrip('/')}/v1/ops/reconcile",
        data=json.dumps(payload).encode("utf-8"),
        headers={
            "Authorization": f"Bearer {token}",
            "Content-Type": "application/json",
            "Accept": "application/json",
        },
        method="POST",
    )
    try:
        with urlopen(request, timeout=300) as response:
            result = json.loads(response.read().decode("utf-8"))
    except HTTPError as exc:
        detail = exc.read().decode("utf-8", errors="replace")[:1000]
        raise RuntimeError(f"Gateway returned HTTP {exc.code}: {detail}") from exc
    except URLError as exc:
        raise RuntimeError(f"Cannot reach Memory Gateway: {exc.reason}") from exc
    except (TimeoutError, json.JSONDecodeError) as exc:
        raise RuntimeError(f"Invalid or timed-out gateway response: {type(exc).__name__}") from exc
    if not isinstance(result, dict):
        raise RuntimeError("Gateway returned an unexpected response")
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--url",
        default=os.getenv("AUTOMINDAI_MEMORY_URL", "http://127.0.0.1:8766"),
        help="Memory Gateway base URL (default: AUTOMINDAI_MEMORY_URL or localhost)",
    )
    parser.add_argument(
        "--batch-size", type=int, default=16,
        help="Notes per request, 1..64 (default: 16)",
    )
    args = parser.parse_args()
    if not 1 <= args.batch_size <= 64:
        parser.error("--batch-size must be between 1 and 64")

    token = os.getenv("AUTOMINDAI_MEMORY_TOKEN", "")
    if not token:
        parser.error("Set AUTOMINDAI_MEMORY_TOKEN before running reconciliation")

    cursor = None
    totals = {"scanned": 0, "enqueued": 0, "upserts": 0, "deletes": 0, "skipped_changed": 0}
    batch_number = 0
    try:
        while True:
            payload = {"limit": args.batch_size}
            if cursor:
                payload["after_id"] = cursor
            result = post_batch(args.url, token, payload)
            batch_number += 1
            for key in totals:
                totals[key] += int(result.get(key, 0))
            print(
                "batch={batch} scanned={scanned} enqueued={enqueued} "
                "upserts={upserts} deletes={deletes} skipped_changed={skipped}".format(
                    batch=batch_number,
                    scanned=result.get("scanned", 0),
                    enqueued=result.get("enqueued", 0),
                    upserts=result.get("upserts", 0),
                    deletes=result.get("deletes", 0),
                    skipped=result.get("skipped_changed", 0),
                ),
                flush=True,
            )
            if not result.get("has_more", False):
                break
            next_cursor = result.get("next_cursor")
            if not next_cursor or next_cursor == cursor:
                raise RuntimeError("Pagination did not advance; stopping to avoid an infinite loop")
            cursor = next_cursor
    except RuntimeError as exc:
        print(f"Reconciliation stopped: {exc}", file=sys.stderr)
        return 1

    print("Reconciliation sweep finished.")
    print(json.dumps(totals, ensure_ascii=False, sort_keys=True))
    print("Outbox delivery continues asynchronously; inspect GET /v1/ops/outbox for queue state.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
