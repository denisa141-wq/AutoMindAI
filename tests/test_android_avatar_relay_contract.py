#!/usr/bin/env python3
"""Static contract checks for ordered and generation-safe Android avatar relay events."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
CLIENT = ROOT / "android/app/src/main/java/com/automindai/AvatarRelayClient.kt"


def main() -> None:
    source = CLIENT.read_text(encoding="utf-8")

    # Opening/replacing the socket and resetting its session belong to one lock scope.
    connect_region = source.split("fun connect(", 1)[1].split("fun sendState(", 1)[0]
    socket_setup = connect_region.split("synchronized(lock) {", 1)[1]
    assert "sequence = 0L" in socket_setup
    assert "sessionId = null" in socket_setup
    assert "socket = client.newWebSocket" in socket_setup

    # Stale callbacks from an old socket must never mutate or announce a new session.
    assert "if (!isCurrentSocket(webSocket)) return" in source
    assert "private fun isCurrentSocket(webSocket: WebSocket): Boolean" in source
    for callback in ("onOpen", "onClosed", "onFailure"):
        assert callback in source
    assert 'if (current) onState("Аватар отключён")' in source
    assert 'if (current) onState("Сессия аватара закрыта")' in source
    assert "if (!current) return" in source  # fail() ignores stale protocol errors

    # Sequence allocation and WebSocket enqueue must remain one atomic operation.
    assert "private inline fun sendSequenced(" in source
    sequencer = source.split("private inline fun sendSequenced(", 1)[1].split(
        "fun disconnect()", 1
    )[0]
    assert "= synchronized(lock)" in sequencer
    assert "sequence = nextSequence" in sequencer
    assert "sendEnvelope(envelope)" in sequencer
    assert sequencer.index("sequence = nextSequence") < sequencer.index("sendEnvelope(envelope)")
    for method in ("sendState", "sendSpeechStarted", "sendSpeechEnded"):
        pattern = rf"fun {method}\([^)]*\): Boolean\s*=\s*sendSequenced"
        assert re.search(pattern, source, flags=re.DOTALL), (
            f"{method} bypasses the ordered sequencer"
        )

    # The former split-phase pattern allocated under lock and sent afterwards.
    assert "val envelope = synchronized(lock)" not in source
    print("Android avatar relay sequence/lifecycle contract checks passed.")


if __name__ == "__main__":
    main()
