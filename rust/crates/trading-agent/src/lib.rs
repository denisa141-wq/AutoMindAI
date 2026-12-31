//! Rust trading-agent foundation.
//!
//! The first release intentionally exposes risk checks and deterministic paper
//! execution only. There is no live exchange adapter or credential path.

pub mod backtest;
pub mod paper;
pub mod risk;
pub mod strategy;

pub use backtest::{
    BacktestConfig, BacktestError, BacktestResult, ClosedTrade, EquityPoint, TemporalHoldoutConfig,
    TemporalHoldoutResult, run_backtest, run_temporal_holdout,
};
pub use paper::{PaperExecutionModel, PaperFill, TradingError, TradingRuntime};
pub use risk::{
    AccountSnapshot, ApprovedOrder, MarketSnapshot, OrderIntent, OrderSide, PositionSnapshot,
    RiskEngine, RiskError, RiskLimits,
};

pub use strategy::{
    Candle, MovingAverageCrossover, SignalAction, Strategy, StrategyDecision, StrategyError,
};
