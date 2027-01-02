import asyncio
import os
import stat
import tempfile
import unittest
import uuid
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import device_gateway  # noqa: E402


class DeviceGatewayPersistentStateTests(unittest.TestCase):
    def test_sequence_and_idempotency_survive_gateway_restart(self):
        async def run():
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "state.sqlite3"
                first = device_gateway.DeviceGatewayHub("gateway-node", str(path))
                key = str(uuid.uuid4())
                self.assertEqual(1, await first.next_sequence("android-primary"))
                self.assertEqual(
                    "new",
                    await first.reserve_message(
                        "android-primary", 1, key, expires_at_unix=2_000_000_600
                    ),
                )
                await first.aclose()

                restarted = device_gateway.DeviceGatewayHub("gateway-node", str(path))
                self.assertEqual(2, await restarted.next_sequence("android-primary"))
                self.assertEqual(
                    "duplicate",
                    await restarted.reserve_message("android-primary", 1, key),
                )
                self.assertEqual(
                    "idempotency_conflict",
                    await restarted.reserve_message("android-primary", 2, key),
                )
                self.assertEqual(
                    "replay",
                    await restarted.reserve_message("android-primary", 1, str(uuid.uuid4())),
                )
                self.assertEqual(
                    "sequence_gap",
                    await restarted.reserve_message("android-primary", 3, str(uuid.uuid4())),
                )
                self.assertEqual(
                    "new",
                    await restarted.reserve_message("android-primary", 2, str(uuid.uuid4())),
                )
                self.assertEqual(3, await restarted.next_sequence("android-primary"))
                await restarted.aclose()
        asyncio.run(run())

    def test_concurrent_gateway_processes_cannot_reserve_the_same_sequence_twice(self):
        async def run():
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "state.sqlite3"
                first = device_gateway.DeviceGatewayHub("gateway-a", str(path))
                second = device_gateway.DeviceGatewayHub("gateway-b", str(path))
                results = await asyncio.gather(
                    first.reserve_message("android-primary", 1, str(uuid.uuid4())),
                    second.reserve_message("android-primary", 1, str(uuid.uuid4())),
                )
                self.assertCountEqual(["new", "replay"], results)
                self.assertEqual(2, await first.next_sequence("android-primary"))
                await first.aclose()
                await second.aclose()
        asyncio.run(run())

    def test_rate_limit_survives_restart_and_resets_after_window(self):
        async def run():
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "state.sqlite3"
                first = device_gateway.DeviceGatewayHub("gateway-node", str(path))
                for sequence in range(1, 121):
                    self.assertEqual(
                        "new",
                        await first.reserve_message(
                            "android-primary", sequence, str(uuid.uuid4()), now_unix=10_000
                        ),
                    )
                self.assertEqual(
                    "rate_limited",
                    await first.reserve_message(
                        "android-primary", 121, str(uuid.uuid4()), now_unix=10_000
                    ),
                )
                await first.aclose()

                restarted = device_gateway.DeviceGatewayHub("gateway-node", str(path))
                self.assertEqual(
                    "rate_limited",
                    await restarted.reserve_message(
                        "android-primary", 121, str(uuid.uuid4()), now_unix=10_000
                    ),
                )
                self.assertEqual(
                    "new",
                    await restarted.reserve_message(
                        "android-primary", 121, str(uuid.uuid4()), now_unix=10_061
                    ),
                )
                await restarted.aclose()
        asyncio.run(run())

    def test_idempotency_keys_are_scoped_to_device_and_expire_with_message(self):
        async def run():
            with tempfile.TemporaryDirectory() as directory:
                hub = device_gateway.DeviceGatewayHub(
                    "gateway-node", str(Path(directory) / "state.sqlite3")
                )
                key = str(uuid.uuid4())
                self.assertEqual(
                    "new",
                    await hub.reserve_message(
                        "android-primary", 1, key, expires_at_unix=1_010, now_unix=1_000
                    ),
                )
                self.assertEqual(
                    "duplicate",
                    await hub.reserve_message("android-primary", 1, key, now_unix=1_001),
                )
                self.assertEqual(
                    "idempotency_conflict",
                    await hub.reserve_message("desktop-pc", 1, key, now_unix=1_001),
                )
                self.assertEqual(
                    "new",
                    await hub.reserve_message(
                        "android-primary", 2, key, expires_at_unix=2_010, now_unix=1_011
                    ),
                )
                await hub.aclose()
        asyncio.run(run())


    def test_sequence_must_fit_sqlite_signed_integer(self):
        async def run():
            with tempfile.TemporaryDirectory() as directory:
                hub = device_gateway.DeviceGatewayHub(
                    "gateway-node", str(Path(directory) / "state.sqlite3")
                )
                self.assertEqual(
                    "invalid_sequence",
                    await hub.reserve_message("android-primary", 1 << 63, str(uuid.uuid4())),
                )
                with self.assertRaisesRegex(ValueError, "signed 64-bit"):
                    hub._state_store.reserve_message(
                        "android-primary", 1 << 63, str(uuid.uuid4())
                    )
                await hub.aclose()
        asyncio.run(run())

    def test_signed_64_bit_maximum_sequence_is_accepted_once_in_sqlite(self):
        async def run():
            with tempfile.TemporaryDirectory() as directory:
                hub = device_gateway.DeviceGatewayHub(
                    "gateway-node", str(Path(directory) / "state.sqlite3")
                )
                maximum = device_gateway.MAX_SEQUENCE
                hub._state_store._connection.execute(
                    "INSERT INTO device_gateway_sequence(device_id, last_sequence) VALUES (?, ?)",
                    ("android-primary", maximum - 1),
                )
                self.assertEqual(maximum, await hub.next_sequence("android-primary"))
                self.assertEqual(
                    "new",
                    await hub.reserve_message("android-primary", maximum, str(uuid.uuid4())),
                )
                self.assertEqual(maximum, await hub.next_sequence("android-primary"))
                self.assertEqual(
                    "replay",
                    await hub.reserve_message("android-primary", maximum, str(uuid.uuid4())),
                )
                await hub.aclose()
        asyncio.run(run())

    def test_next_sequence_saturates_at_signed_integer_limit(self):
        async def run():
            with tempfile.TemporaryDirectory() as directory:
                hub = device_gateway.DeviceGatewayHub(
                    "gateway-node", str(Path(directory) / "state.sqlite3")
                )
                hub._state_store._connection.execute(
                    "INSERT INTO device_gateway_sequence(device_id, last_sequence) VALUES (?, ?)",
                    ("android-primary", device_gateway.MAX_SEQUENCE),
                )
                self.assertEqual(device_gateway.MAX_SEQUENCE, await hub.next_sequence("android-primary"))
                self.assertEqual(
                    "replay",
                    await hub.reserve_message(
                        "android-primary", device_gateway.MAX_SEQUENCE, str(uuid.uuid4())
                    ),
                )
                await hub.aclose()
        asyncio.run(run())

    def test_database_file_permissions_are_restricted(self):
        if os.name != "posix":
            self.skipTest("POSIX file permission bits are not portable to Windows ACLs")
        async def run():
            with tempfile.TemporaryDirectory() as directory:
                parent = Path(directory) / "private"
                parent.mkdir(mode=0o700)
                path = parent / "state.sqlite3"
                hub = device_gateway.DeviceGatewayHub("gateway-node", str(path))
                self.assertEqual(0o600, stat.S_IMODE(path.stat().st_mode))
                await hub.aclose()
        asyncio.run(run())

    def test_state_database_refuses_a_world_accessible_directory(self):
        if os.name != "posix":
            self.skipTest("POSIX directory permission bits are not portable to Windows ACLs")
        with tempfile.TemporaryDirectory() as directory:
            parent = Path(directory) / "public"
            parent.mkdir(mode=0o755)
            os.chmod(parent, 0o755)
            with self.assertRaisesRegex(ValueError, "must be private"):
                device_gateway.DeviceGatewayHub("gateway-node", str(parent / "state.sqlite3"))

    def test_closed_hub_does_not_fall_back_to_volatile_state(self):
        async def run():
            with tempfile.TemporaryDirectory() as directory:
                hub = device_gateway.DeviceGatewayHub(
                    "gateway-node", str(Path(directory) / "state.sqlite3")
                )
                await hub.aclose()
                with self.assertRaisesRegex(RuntimeError, "database is closed"):
                    await hub.next_sequence("android-primary")
        asyncio.run(run())

    def test_state_database_requires_absolute_persistent_file_path(self):
        with self.assertRaises(ValueError):
            device_gateway.DeviceGatewayHub("gateway-node", "relative/state.sqlite3")
        with self.assertRaises(ValueError):
            device_gateway.DeviceGatewayHub("gateway-node", ":memory:")


if __name__ == "__main__":
    unittest.main()

