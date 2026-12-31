# AutoMindAI Rust workspace

This is the first Rust workspace in the AutoMindAI source tree. It is intentionally
independent from the Android/Qt C++ build so Rust is not a mandatory dependency
for existing builds.

Workspace members:
- automindai-agent-runtime: local service discovery and peer trust contracts.
- automindai-trading-agent: trading risk checks, deterministic paper execution, and event-driven OHLCV backtesting.

## Toolchain

Install stable Rust with rustup, then run:

    cargo fmt --all -- --check
    cargo clippy --workspace --all-targets -- -D warnings
    cargo test --workspace --locked
    cargo run -p automindai-trading-agent -- --self-check\n    cargo run -p automindai-trading-agent -- --backtest-self-check

The workspace uses one Cargo.lock and a shared target directory.

## Operating boundary

The trading agent is paper-only. It has no exchange account connector, no
API-key configuration, no withdrawal capability, and no live order submission.

The OHLCV backtester reports net closed-trade profit factor, expectancy per
trade, average win and average loss alongside return, drawdown and fees. A
temporal holdout split warms a fresh strategy on the chronological training
prefix, ignores all training signals for execution, and evaluates only the
later test suffix. This is a single out-of-sample split, not walk-forward
optimisation; it cannot replace a separate untouched dataset or real market
data quality checks. Open positions are marked to market at the final close
and are not force-liquidated at the end of a replay.

Local mDNS discovery reports candidates as untrusted. A peer must be checked
against the trusted-device registry before any connection or capability use.

Android must implement the same service record contract using Android NSD APIs;
this Rust crate is for supported desktop/server targets and is not an Android
library.
