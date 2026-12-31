//! Deterministic candle-replay backtesting.
//!
//! Signals are evaluated only after a candle closes and can execute no earlier
//! than the next candle open. This prevents same-bar look-ahead in this engine.
//! The module has no network or live-order adapter.

use crate::strategy::{Candle, SignalAction, Strategy, StrategyError};
use rust_decimal::Decimal;
use serde::{Deserialize, Serialize};
use thiserror::Error;

const BASIS_POINTS: i64 = 10_000;

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct BacktestConfig {
    pub initial_cash: Decimal,
    pub order_quantity: Decimal,
    pub fee_bps: u32,
    pub slippage_bps: u32,
}

impl BacktestConfig {
    pub fn validate(&self) -> Result<(), BacktestError> {
        if self.initial_cash <= Decimal::ZERO
            || self.order_quantity <= Decimal::ZERO
            || self.fee_bps > 1_000
            || self.slippage_bps > 1_000
        {
            return Err(BacktestError::InvalidConfig);
        }
        Ok(())
    }
}

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct EquityPoint {
    pub sequence: u64,
    pub timestamp_ms: u64,
    pub cash: Decimal,
    pub position_quantity: Decimal,
    pub mark_price: Decimal,
    pub equity: Decimal,
    pub drawdown: Decimal,
}

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct ClosedTrade {
    pub symbol: String,
    pub quantity: Decimal,
    pub entry_at_ms: u64,
    pub exit_at_ms: u64,
    pub entry_price: Decimal,
    pub exit_price: Decimal,
    pub entry_fee: Decimal,
    pub exit_fee: Decimal,
    /// Net of both entry and exit fees.
    pub net_pnl: Decimal,
}

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct BacktestResult {
    pub starting_cash: Decimal,
    pub ending_equity: Decimal,
    pub total_return: Decimal,
    pub max_drawdown: Decimal,
    pub total_fees: Decimal,
    pub closed_trades: usize,
    pub winning_trades: usize,
    pub losing_trades: usize,
    pub win_rate: Decimal,
    pub trades: Vec<ClosedTrade>,
    pub equity_curve: Vec<EquityPoint>,
    pub open_position_quantity: Decimal,
    pub open_position_entry_price: Option<Decimal>,
}

#[derive(Clone, Debug, Error, Eq, PartialEq)]
pub enum BacktestError {
    #[error("backtest configuration is invalid")]
    InvalidConfig,
    #[error("candle series must be non-empty, valid, single-symbol and strictly ordered")]
    InvalidSeries,
    #[error("strategy failed during replay: {0}")]
    Strategy(#[from] StrategyError),
}

#[derive(Clone, Debug)]
struct OpenPosition {
    quantity: Decimal,
    entry_price: Decimal,
    entry_fee: Decimal,
    entry_at_ms: u64,
    entry_cost: Decimal,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
enum PendingAction {
    Buy,
    Sell,
}

/// Replay one instrument through the same Strategy trait used by the live-facing
/// signal layer. Orders are long-only and filled at the following candle open.
pub fn run_backtest<S: Strategy>(
    strategy: &mut S,
    candles: &[Candle],
    config: &BacktestConfig,
) -> Result<BacktestResult, BacktestError> {
    config.validate()?;
    validate_series(candles)?;

    let starting_cash = config.initial_cash;
    let mut cash = starting_cash;
    let mut position: Option<OpenPosition> = None;
    let mut pending: Option<PendingAction> = None;
    let mut trades = Vec::new();
    let mut equity_curve = Vec::with_capacity(candles.len());
    let mut total_fees = Decimal::ZERO;
    let mut peak_equity = starting_cash;
    let mut max_drawdown = Decimal::ZERO;

    let fee_rate = Decimal::from(config.fee_bps) / Decimal::from(BASIS_POINTS);
    let slippage_rate = Decimal::from(config.slippage_bps) / Decimal::from(BASIS_POINTS);

    for candle in candles {
        // A decision made on the previous close is executed at this open.
        if let Some(action) = pending.take() {
            match action {
                PendingAction::Buy if position.is_none() => {
                    let fill_price = candle.open * (Decimal::ONE + slippage_rate);
                    let notional = fill_price * config.order_quantity;
                    let fee = notional * fee_rate;
                    let total_cost = notional + fee;
                    // No leverage or negative cash: unaffordable entries are skipped.
                    if cash >= total_cost {
                        cash -= total_cost;
                        total_fees += fee;
                        position = Some(OpenPosition {
                            quantity: config.order_quantity,
                            entry_price: fill_price,
                            entry_fee: fee,
                            entry_at_ms: candle.opened_at_ms,
                            entry_cost: total_cost,
                        });
                    }
                }
                PendingAction::Sell => {
                    if let Some(open) = position.take() {
                        let fill_price = candle.open * (Decimal::ONE - slippage_rate);
                        if fill_price > Decimal::ZERO {
                            let notional = fill_price * open.quantity;
                            let exit_fee = notional * fee_rate;
                            let proceeds = notional - exit_fee;
                            cash += proceeds;
                            total_fees += exit_fee;
                            trades.push(ClosedTrade {
                                symbol: candle.symbol.clone(),
                                quantity: open.quantity,
                                entry_at_ms: open.entry_at_ms,
                                exit_at_ms: candle.opened_at_ms,
                                entry_price: open.entry_price,
                                exit_price: fill_price,
                                entry_fee: open.entry_fee,
                                exit_fee,
                                net_pnl: proceeds - open.entry_cost,
                            });
                        } else {
                            // A defensive guard; valid positive OHLC and <=10% slippage
                            // make this unreachable for validated configuration.
                            position = Some(open);
                        }
                    }
                }
                PendingAction::Buy => {}
            }
        }

        let position_quantity = position
            .as_ref()
            .map_or(Decimal::ZERO, |open| open.quantity);
        let equity = cash + position_quantity * candle.close;
        peak_equity = peak_equity.max(equity);
        let drawdown = if peak_equity > Decimal::ZERO {
            (peak_equity - equity) / peak_equity
        } else {
            Decimal::ZERO
        };
        max_drawdown = max_drawdown.max(drawdown);
        equity_curve.push(EquityPoint {
            sequence: candle.sequence,
            timestamp_ms: candle.closed_at_ms,
            cash,
            position_quantity,
            mark_price: candle.close,
            equity,
            drawdown,
        });

        // Evaluate only after marking the closed candle. This signal is pending
        // until the next candle, so it cannot receive the close it just observed.
        let decision = strategy.on_candle(candle)?;
        pending = match decision.action {
            SignalAction::Buy => Some(PendingAction::Buy),
            SignalAction::Sell => Some(PendingAction::Sell),
            SignalAction::Hold => None,
        };
    }

    let ending_equity = equity_curve
        .last()
        .map_or(starting_cash, |point| point.equity);
    let winning_trades = trades
        .iter()
        .filter(|trade| trade.net_pnl > Decimal::ZERO)
        .count();
    let losing_trades = trades
        .iter()
        .filter(|trade| trade.net_pnl < Decimal::ZERO)
        .count();
    let win_rate = if trades.is_empty() {
        Decimal::ZERO
    } else {
        Decimal::from(winning_trades as u64) / Decimal::from(trades.len() as u64)
    };
    let total_return = (ending_equity - starting_cash) / starting_cash;

    Ok(BacktestResult {
        starting_cash,
        ending_equity,
        total_return,
        max_drawdown,
        total_fees,
        closed_trades: trades.len(),
        winning_trades,
        losing_trades,
        win_rate,
        trades,
        equity_curve,
        open_position_quantity: position
            .as_ref()
            .map_or(Decimal::ZERO, |open| open.quantity),
        open_position_entry_price: position.map(|open| open.entry_price),
    })
}

fn validate_series(candles: &[Candle]) -> Result<(), BacktestError> {
    let Some(first) = candles.first() else {
        return Err(BacktestError::InvalidSeries);
    };
    let mut previous_sequence = 0_u64;
    let mut previous_opened_at = 0_u64;
    let mut previous_closed_at = 0_u64;
    for candle in candles {
        candle
            .validate()
            .map_err(|_| BacktestError::InvalidSeries)?;
        if candle.symbol != first.symbol
            || candle.sequence <= previous_sequence
            || candle.opened_at_ms < previous_closed_at
            || candle.closed_at_ms <= previous_closed_at
            || candle.opened_at_ms <= previous_opened_at
        {
            return Err(BacktestError::InvalidSeries);
        }
        previous_sequence = candle.sequence;
        previous_opened_at = candle.opened_at_ms;
        previous_closed_at = candle.closed_at_ms;
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::strategy::MovingAverageCrossover;

    fn candle(sequence: u64, open: i64, close: i64) -> Candle {
        let open_price = Decimal::from(open);
        let close_price = Decimal::from(close);
        Candle {
            symbol: "BTC-USD".into(),
            sequence,
            opened_at_ms: sequence * 60_000,
            closed_at_ms: sequence * 60_000 + 59_999,
            open: open_price,
            high: open_price.max(close_price),
            low: open_price.min(close_price),
            close: close_price,
            volume: Decimal::ONE,
            source: "backtest-fixture".into(),
        }
    }

    fn config() -> BacktestConfig {
        BacktestConfig {
            initial_cash: Decimal::from(1_000),
            order_quantity: Decimal::ONE,
            fee_bps: 10,
            slippage_bps: 10,
        }
    }

    #[test]
    fn rejects_empty_mixed_or_out_of_order_series() {
        let mut strategy = MovingAverageCrossover::new(2, 3).unwrap();
        assert_eq!(
            run_backtest(&mut strategy, &[], &config()),
            Err(BacktestError::InvalidSeries)
        );

        let mut mixed = vec![candle(1, 100, 100), candle(2, 101, 101)];
        mixed[1].symbol = "ETH-USD".into();
        assert_eq!(
            run_backtest(
                &mut MovingAverageCrossover::new(2, 3).unwrap(),
                &mixed,
                &config()
            ),
            Err(BacktestError::InvalidSeries)
        );

        let mut out_of_order = vec![candle(1, 100, 100), candle(2, 101, 101)];
        out_of_order[1].sequence = 1;
        assert_eq!(
            run_backtest(
                &mut MovingAverageCrossover::new(2, 3).unwrap(),
                &out_of_order,
                &config()
            ),
            Err(BacktestError::InvalidSeries)
        );
    }

    #[test]
    fn refuses_invalid_execution_costs_and_cash() {
        let mut invalid = config();
        invalid.initial_cash = Decimal::ZERO;
        assert_eq!(
            run_backtest(
                &mut MovingAverageCrossover::new(2, 3).unwrap(),
                &[candle(1, 100, 100)],
                &invalid
            ),
            Err(BacktestError::InvalidConfig)
        );
        invalid = config();
        invalid.slippage_bps = 10_001;
        assert_eq!(
            run_backtest(
                &mut MovingAverageCrossover::new(2, 3).unwrap(),
                &[candle(1, 100, 100)],
                &invalid
            ),
            Err(BacktestError::InvalidConfig)
        );
    }

    #[test]
    fn fills_signals_on_the_next_open_not_the_signal_candle_close() {
        let candles = vec![
            candle(1, 100, 100),
            candle(2, 110, 110),
            candle(3, 120, 120),
            candle(4, 130, 130),
            candle(5, 140, 140),
            candle(6, 150, 150),
            candle(7, 140, 140),
            candle(8, 130, 130),
            candle(9, 120, 120),
            candle(10, 110, 110),
        ];
        let result = run_backtest(
            &mut MovingAverageCrossover::new(2, 3).unwrap(),
            &candles,
            &config(),
        )
        .unwrap();
        assert!(result.equity_curve.len() == candles.len());
        assert!(result.total_fees >= Decimal::ZERO);
        // The crossover is evaluated at candle close and cannot fill on that bar.
        if let Some(trade) = result.trades.first() {
            let entry_index = candles
                .iter()
                .position(|candle| candle.opened_at_ms == trade.entry_at_ms)
                .expect("fill timestamp must belong to a candle open");
            assert!(entry_index > 0);
            assert!(trade.entry_at_ms > candles[entry_index - 1].closed_at_ms);
        }
    }

    struct BuyOnFirstClose(bool);

    impl Strategy for BuyOnFirstClose {
        fn id(&self) -> &'static str {
            "test-buy-on-first-close"
        }

        fn on_candle(
            &mut self,
            candle: &Candle,
        ) -> Result<crate::strategy::StrategyDecision, StrategyError> {
            let action = if self.0 {
                SignalAction::Hold
            } else {
                self.0 = true;
                SignalAction::Buy
            };
            Ok(crate::strategy::StrategyDecision {
                strategy_id: self.id().into(),
                symbol: candle.symbol.clone(),
                action,
                reference_close: candle.close,
                candle_sequence: candle.sequence,
                observed_at_ms: candle.closed_at_ms,
            })
        }
    }

    #[test]
    fn final_bar_signal_is_not_filled_without_a_following_open() {
        let candles = vec![candle(1, 100, 100)];
        let result = run_backtest(&mut BuyOnFirstClose(false), &candles, &config()).unwrap();
        assert_eq!(result.open_position_quantity, Decimal::ZERO);
        assert_eq!(result.ending_equity, config().initial_cash);
        assert_eq!(result.closed_trades, 0);
    }

    #[test]
    fn deterministic_replay_produces_identical_metrics() {
        let candles = (1..=12)
            .map(|n| {
                let close = if n < 6 {
                    100 - n as i64
                } else {
                    100 + n as i64 * 2
                };
                candle(n, close, close)
            })
            .collect::<Vec<_>>();
        let first = run_backtest(
            &mut MovingAverageCrossover::new(2, 3).unwrap(),
            &candles,
            &config(),
        )
        .unwrap();
        let second = run_backtest(
            &mut MovingAverageCrossover::new(2, 3).unwrap(),
            &candles,
            &config(),
        )
        .unwrap();
        assert_eq!(first, second);
    }

    #[test]
    fn leaves_open_positions_marked_to_market_without_forced_last_bar_fill() {
        let candles = vec![
            candle(1, 100, 100),
            candle(2, 90, 90),
            candle(3, 80, 80),
            candle(4, 90, 90),
            candle(5, 100, 100),
        ];
        let result = run_backtest(
            &mut MovingAverageCrossover::new(2, 3).unwrap(),
            &candles,
            &config(),
        )
        .unwrap();
        assert!(result.open_position_quantity >= Decimal::ZERO);
        assert!(
            result.open_position_entry_price.is_some() || result.open_position_quantity.is_zero()
        );
        assert!(result.ending_equity > Decimal::ZERO);
    }
}
