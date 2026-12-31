use rust_decimal::Decimal;
use serde::{Deserialize, Serialize};
use std::collections::VecDeque;
use thiserror::Error;

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct Candle {
    pub symbol: String,
    pub sequence: u64,
    pub opened_at_ms: u64,
    pub closed_at_ms: u64,
    pub open: Decimal,
    pub high: Decimal,
    pub low: Decimal,
    pub close: Decimal,
    pub volume: Decimal,
    pub source: String,
}

impl Candle {
    pub fn validate(&self) -> Result<(), StrategyError> {
        if self.symbol.is_empty()
            || self.symbol.len() > 32
            || !self.symbol.bytes().all(|byte| {
                byte.is_ascii_uppercase()
                    || byte.is_ascii_digit()
                    || matches!(byte, b'-' | b'_' | b'.')
            })
            || self.source.is_empty()
            || self.source.len() > 64
        {
            return Err(StrategyError::InvalidCandle("invalid symbol or source"));
        }
        if self.sequence == 0
            || self.opened_at_ms == 0
            || self.closed_at_ms <= self.opened_at_ms
            || self.open <= Decimal::ZERO
            || self.high <= Decimal::ZERO
            || self.low <= Decimal::ZERO
            || self.close <= Decimal::ZERO
            || self.volume < Decimal::ZERO
            || self.high < self.low
            || self.high < self.open
            || self.high < self.close
            || self.low > self.open
            || self.low > self.close
        {
            return Err(StrategyError::InvalidCandle(
                "OHLCV fields are inconsistent",
            ));
        }
        Ok(())
    }
}

#[derive(Clone, Copy, Debug, Eq, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum SignalAction {
    Hold,
    Buy,
    Sell,
}

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct StrategyDecision {
    pub strategy_id: String,
    pub symbol: String,
    pub action: SignalAction,
    pub reference_close: Decimal,
    pub candle_sequence: u64,
    pub observed_at_ms: u64,
}

#[derive(Clone, Debug, Error, Eq, PartialEq)]
pub enum StrategyError {
    #[error("invalid candle: {0}")]
    InvalidCandle(&'static str),
    #[error("candle sequence must strictly increase")]
    OutOfOrderCandle,
    #[error("one strategy instance cannot mix instruments")]
    SymbolChanged,
    #[error("moving-average periods must be nonzero and fast must be smaller than slow")]
    InvalidPeriods,
}

pub trait Strategy: Send {
    fn id(&self) -> &'static str;
    fn on_candle(&mut self, candle: &Candle) -> Result<StrategyDecision, StrategyError>;
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
enum Trend {
    Above,
    Below,
}

#[derive(Debug)]
pub struct MovingAverageCrossover {
    fast_period: usize,
    slow_period: usize,
    closes: VecDeque<Decimal>,
    last_sequence: u64,
    previous_trend: Option<Trend>,
    symbol: Option<String>,
}

impl MovingAverageCrossover {
    pub fn new(fast_period: usize, slow_period: usize) -> Result<Self, StrategyError> {
        if fast_period == 0 || slow_period == 0 || fast_period >= slow_period {
            return Err(StrategyError::InvalidPeriods);
        }
        Ok(Self {
            fast_period,
            slow_period,
            closes: VecDeque::with_capacity(slow_period),
            last_sequence: 0,
            previous_trend: None,
            symbol: None,
        })
    }

    fn average(values: impl Iterator<Item = Decimal>, count: usize) -> Decimal {
        values.fold(Decimal::ZERO, |sum, value| sum + value) / Decimal::from(count as u64)
    }
}

impl Strategy for MovingAverageCrossover {
    fn id(&self) -> &'static str {
        "moving-average-crossover-v1"
    }

    fn on_candle(&mut self, candle: &Candle) -> Result<StrategyDecision, StrategyError> {
        candle.validate()?;
        if candle.sequence <= self.last_sequence {
            return Err(StrategyError::OutOfOrderCandle);
        }
        if self
            .symbol
            .as_deref()
            .is_some_and(|symbol| symbol != candle.symbol)
        {
            return Err(StrategyError::SymbolChanged);
        }
        self.symbol = Some(candle.symbol.clone());
        self.last_sequence = candle.sequence;
        self.closes.push_back(candle.close);
        while self.closes.len() > self.slow_period {
            self.closes.pop_front();
        }

        let action = if self.closes.len() < self.slow_period {
            SignalAction::Hold
        } else {
            let fast_start = self.closes.len() - self.fast_period;
            let fast = Self::average(
                self.closes.iter().skip(fast_start).copied(),
                self.fast_period,
            );
            let slow = Self::average(self.closes.iter().copied(), self.slow_period);
            let trend = if fast > slow {
                Trend::Above
            } else {
                Trend::Below
            };
            let decision = match (self.previous_trend, trend) {
                (Some(Trend::Below), Trend::Above) => SignalAction::Buy,
                (Some(Trend::Above), Trend::Below) => SignalAction::Sell,
                _ => SignalAction::Hold,
            };
            self.previous_trend = Some(trend);
            decision
        };

        Ok(StrategyDecision {
            strategy_id: self.id().to_owned(),
            symbol: candle.symbol.clone(),
            action,
            reference_close: candle.close,
            candle_sequence: candle.sequence,
            observed_at_ms: candle.closed_at_ms,
        })
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn candle(sequence: u64, close: i64) -> Candle {
        let price = Decimal::from(close);
        Candle {
            symbol: "BTC-USD".into(),
            sequence,
            opened_at_ms: sequence * 60_000,
            closed_at_ms: sequence * 60_000 + 59_999,
            open: price,
            high: price,
            low: price,
            close: price,
            volume: Decimal::ONE,
            source: "fixture".into(),
        }
    }

    #[test]
    fn rejects_invalid_ohlcv_and_out_of_order_events() {
        let mut invalid = candle(1, 100);
        invalid.high = Decimal::new(99, 0);
        assert!(invalid.validate().is_err());

        let mut strategy = MovingAverageCrossover::new(2, 3).unwrap();
        strategy.on_candle(&candle(2, 100)).unwrap();
        assert_eq!(
            strategy.on_candle(&candle(2, 101)),
            Err(StrategyError::OutOfOrderCandle)
        );
    }

    #[test]
    fn emits_only_on_a_confirmed_fast_slow_cross() {
        let mut strategy = MovingAverageCrossover::new(2, 3).unwrap();
        let prices = [10, 9, 8, 10, 12, 14];
        let signals = prices
            .iter()
            .enumerate()
            .map(|(index, price)| {
                strategy
                    .on_candle(&candle(index as u64 + 1, *price))
                    .unwrap()
                    .action
            })
            .collect::<Vec<_>>();
        assert_eq!(
            signals,
            vec![
                SignalAction::Hold,
                SignalAction::Hold,
                SignalAction::Hold,
                SignalAction::Hold,
                SignalAction::Buy,
                SignalAction::Hold
            ]
        );
    }

    #[test]
    fn refuses_to_mix_different_instruments_in_one_strategy_state() {
        let mut strategy = MovingAverageCrossover::new(2, 3).unwrap();
        strategy.on_candle(&candle(1, 100)).unwrap();
        let mut other = candle(2, 101);
        other.symbol = "ETH-USD".into();
        assert_eq!(
            strategy.on_candle(&other),
            Err(StrategyError::SymbolChanged)
        );
    }

    #[test]
    fn validates_strategy_periods() {
        assert_eq!(
            MovingAverageCrossover::new(3, 3).unwrap_err(),
            StrategyError::InvalidPeriods
        );
    }
}
