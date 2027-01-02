use rust_decimal::Decimal;
use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;
use thiserror::Error;
use uuid::Uuid;

const BASIS_POINTS: i64 = 10_000;
const ALLOWED_FUTURE_SKEW_MS: u64 = 5_000;

#[derive(Clone, Copy, Debug, Eq, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum OrderSide {
    Buy,
    Sell,
}

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct MarketSnapshot {
    pub symbol: String,
    pub venue: String,
    pub bid: Decimal,
    pub ask: Decimal,
    pub observed_at_ms: u64,
    pub sequence: u64,
}

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct OrderIntent {
    pub order_id: Uuid,
    pub symbol: String,
    pub side: OrderSide,
    pub quantity: Decimal,
    pub limit_price: Decimal,
    pub created_at_ms: u64,
}

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct PositionSnapshot {
    pub quantity: Decimal,
    pub average_entry_price: Decimal,
}

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct AccountSnapshot {
    pub equity: Decimal,
    pub open_exposure: Decimal,
    pub daily_realized_pnl: Decimal,
    pub positions: BTreeMap<String, PositionSnapshot>,
}

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct RiskLimits {
    pub max_order_notional: Decimal,
    pub max_total_exposure: Decimal,
    pub max_position_quantity: Decimal,
    pub max_daily_loss: Decimal,
    pub max_spread_bps: u32,
    pub max_market_data_age_ms: u64,
}

#[derive(Clone, Debug, Eq, PartialEq)]
pub struct ApprovedOrder {
    pub intent: OrderIntent,
    pub market_sequence: u64,
    /// Exact quote snapshot used by the risk check; sequence numbers may be venue-local.
    pub market_snapshot: MarketSnapshot,
    pub checked_at_ms: u64,
    /// Latest time this approval may be simulated while its source data remains fresh.
    pub valid_until_ms: u64,
    pub order_notional: Decimal,
}

#[derive(Clone, Debug, Error, Eq, PartialEq)]
pub enum RiskError {
    #[error("risk limits are invalid")]
    InvalidLimits,
    #[error("instrument symbol is invalid or does not match market data")]
    InvalidSymbol,
    #[error("order quantity and limit price must be positive")]
    InvalidOrderValues,
    #[error("market quote is invalid")]
    InvalidMarketQuote,
    #[error("account snapshot is invalid")]
    InvalidAccountSnapshot,
    #[error("market data is stale or timestamped in the future")]
    StaleMarketData,
    #[error("order intent is stale or timestamped in the future")]
    StaleOrderIntent,
    #[error("market spread exceeds the configured limit")]
    SpreadTooWide,
    #[error("daily loss limit has been reached")]
    DailyLossLimitReached,
    #[error("order notional exceeds the configured limit")]
    OrderNotionalExceeded,
    #[error("total account exposure would exceed the configured limit")]
    TotalExposureExceeded,
    #[error("position size would exceed the configured limit")]
    PositionLimitExceeded,
}

#[derive(Clone, Debug)]
pub struct RiskEngine {
    limits: RiskLimits,
}

impl RiskEngine {
    pub fn new(limits: RiskLimits) -> Result<Self, RiskError> {
        validate_limits(&limits)?;
        Ok(Self { limits })
    }

    pub fn limits(&self) -> &RiskLimits {
        &self.limits
    }

    pub fn validate(
        &self,
        order: OrderIntent,
        market: &MarketSnapshot,
        account: &AccountSnapshot,
        now_ms: u64,
    ) -> Result<ApprovedOrder, RiskError> {
        if !valid_symbol(&order.symbol) || order.symbol != market.symbol {
            return Err(RiskError::InvalidSymbol);
        }
        if order.quantity <= Decimal::ZERO || order.limit_price <= Decimal::ZERO {
            return Err(RiskError::InvalidOrderValues);
        }
        if market.sequence == 0
            || market.bid <= Decimal::ZERO
            || market.ask < market.bid
            || market.venue.is_empty()
            || market.observed_at_ms == 0
        {
            return Err(RiskError::InvalidMarketQuote);
        }
        if now_ms == 0
            || market.observed_at_ms > now_ms.saturating_add(ALLOWED_FUTURE_SKEW_MS)
            || now_ms.saturating_sub(market.observed_at_ms) > self.limits.max_market_data_age_ms
        {
            return Err(RiskError::StaleMarketData);
        }
        if order.created_at_ms == 0
            || order.created_at_ms > now_ms.saturating_add(ALLOWED_FUTURE_SKEW_MS)
            || now_ms.saturating_sub(order.created_at_ms) > self.limits.max_market_data_age_ms
        {
            return Err(RiskError::StaleOrderIntent);
        }
        let spread_bps = (market.ask - market.bid) * Decimal::from(BASIS_POINTS) / market.bid;
        if spread_bps > Decimal::from(self.limits.max_spread_bps) {
            return Err(RiskError::SpreadTooWide);
        }
        if account.daily_realized_pnl <= -self.limits.max_daily_loss {
            return Err(RiskError::DailyLossLimitReached);
        }
        if account.equity <= Decimal::ZERO
            || account.open_exposure < Decimal::ZERO
            || account.positions.values().any(|position| {
                (position.quantity != Decimal::ZERO
                    && position.average_entry_price <= Decimal::ZERO)
                    || position.average_entry_price < Decimal::ZERO
            })
        {
            return Err(RiskError::InvalidAccountSnapshot);
        }

        let order_notional = order.quantity * order.limit_price;
        if order_notional > self.limits.max_order_notional {
            return Err(RiskError::OrderNotionalExceeded);
        }
        if account.open_exposure + order_notional > self.limits.max_total_exposure {
            return Err(RiskError::TotalExposureExceeded);
        }
        let current_quantity = account
            .positions
            .get(&order.symbol)
            .map_or(Decimal::ZERO, |position| position.quantity);
        if current_quantity.abs() + order.quantity > self.limits.max_position_quantity {
            return Err(RiskError::PositionLimitExceeded);
        }

        let valid_until_ms = market
            .observed_at_ms
            .saturating_add(self.limits.max_market_data_age_ms)
            .min(
                order
                    .created_at_ms
                    .saturating_add(self.limits.max_market_data_age_ms),
            );
        Ok(ApprovedOrder {
            intent: order,
            market_sequence: market.sequence,
            market_snapshot: market.clone(),
            checked_at_ms: now_ms,
            valid_until_ms,
            order_notional,
        })
    }
}

fn validate_limits(limits: &RiskLimits) -> Result<(), RiskError> {
    if limits.max_order_notional <= Decimal::ZERO
        || limits.max_total_exposure <= Decimal::ZERO
        || limits.max_position_quantity <= Decimal::ZERO
        || limits.max_daily_loss <= Decimal::ZERO
        || limits.max_spread_bps == 0
        || limits.max_market_data_age_ms == 0
    {
        return Err(RiskError::InvalidLimits);
    }
    Ok(())
}

fn valid_symbol(symbol: &str) -> bool {
    !symbol.is_empty()
        && symbol.len() <= 32
        && symbol.bytes().all(|byte| {
            byte.is_ascii_uppercase() || byte.is_ascii_digit() || matches!(byte, b'-' | b'_' | b'.')
        })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn limits() -> RiskLimits {
        RiskLimits {
            max_order_notional: Decimal::new(5_000, 2),
            max_total_exposure: Decimal::new(10_000, 2),
            max_position_quantity: Decimal::new(10, 0),
            max_daily_loss: Decimal::new(500, 2),
            max_spread_bps: 100,
            max_market_data_age_ms: 10_000,
        }
    }

    fn market(now: u64) -> MarketSnapshot {
        MarketSnapshot {
            symbol: "BTC-USD".into(),
            venue: "paper-feed".into(),
            bid: Decimal::new(10_000, 2),
            ask: Decimal::new(10_010, 2),
            observed_at_ms: now,
            sequence: 1,
        }
    }

    fn account() -> AccountSnapshot {
        AccountSnapshot {
            equity: Decimal::new(20_000, 2),
            open_exposure: Decimal::new(1_000, 2),
            daily_realized_pnl: Decimal::ZERO,
            positions: BTreeMap::new(),
        }
    }

    fn order(now: u64) -> OrderIntent {
        OrderIntent {
            order_id: Uuid::nil(),
            symbol: "BTC-USD".into(),
            side: OrderSide::Buy,
            quantity: Decimal::new(1, 2),
            limit_price: Decimal::new(10_020, 2),
            created_at_ms: now,
        }
    }

    #[test]
    fn accepts_a_small_order_with_fresh_market_data() {
        let engine = RiskEngine::new(limits()).unwrap();
        assert!(
            engine
                .validate(order(1_000), &market(1_000), &account(), 1_000)
                .is_ok()
        );
    }

    #[test]
    fn rejects_stale_quotes_and_future_timestamps() {
        let engine = RiskEngine::new(limits()).unwrap();
        assert_eq!(
            engine.validate(order(20_000), &market(1_000), &account(), 20_000),
            Err(RiskError::StaleMarketData)
        );
        let mut future = market(20_000);
        future.observed_at_ms = 30_000;
        assert_eq!(
            engine.validate(order(20_000), &future, &account(), 20_000),
            Err(RiskError::StaleMarketData)
        );
    }

    #[test]
    fn blocks_orders_after_daily_loss_limit() {
        let engine = RiskEngine::new(limits()).unwrap();
        let mut state = account();
        state.daily_realized_pnl = Decimal::new(-500, 2);
        assert_eq!(
            engine.validate(order(1_000), &market(1_000), &state, 1_000),
            Err(RiskError::DailyLossLimitReached)
        );
    }

    #[test]
    fn rejects_stale_order_intents_and_invalid_account_positions() {
        let engine = RiskEngine::new(limits()).unwrap();
        let mut stale = order(1_000);
        stale.created_at_ms = 0;
        assert_eq!(
            engine.validate(stale, &market(1_000), &account(), 1_000),
            Err(RiskError::StaleOrderIntent)
        );

        let mut bad_account = account();
        bad_account.positions.insert(
            "BTC-USD".into(),
            PositionSnapshot {
                quantity: Decimal::ONE,
                average_entry_price: Decimal::ZERO,
            },
        );
        assert_eq!(
            engine.validate(order(1_000), &market(1_000), &bad_account, 1_000),
            Err(RiskError::InvalidAccountSnapshot)
        );
    }

    #[test]
    fn blocks_excessive_order_and_portfolio_exposure() {
        let engine = RiskEngine::new(limits()).unwrap();
        let mut large = order(1_000);
        large.quantity = Decimal::new(100, 0);
        assert_eq!(
            engine.validate(large, &market(1_000), &account(), 1_000),
            Err(RiskError::OrderNotionalExceeded)
        );

        let mut state = account();
        state.open_exposure = Decimal::new(9_990, 2);
        assert_eq!(
            engine.validate(order(1_000), &market(1_000), &state, 1_000),
            Err(RiskError::TotalExposureExceeded)
        );
    }

    #[test]
    fn blocks_wide_spread_and_position_growth() {
        let engine = RiskEngine::new(limits()).unwrap();
        let mut wide = market(1_000);
        wide.ask = Decimal::new(10_200, 2);
        assert_eq!(
            engine.validate(order(1_000), &wide, &account(), 1_000),
            Err(RiskError::SpreadTooWide)
        );

        let mut state = account();
        state.positions.insert(
            "BTC-USD".into(),
            PositionSnapshot {
                quantity: Decimal::new(1_000, 2),
                average_entry_price: Decimal::new(10_000, 2),
            },
        );
        assert_eq!(
            engine.validate(order(1_000), &market(1_000), &state, 1_000),
            Err(RiskError::PositionLimitExceeded)
        );
    }

    #[test]
    fn rejects_invalid_risk_limits() {
        let mut invalid = limits();
        invalid.max_daily_loss = Decimal::ZERO;
        assert_eq!(
            RiskEngine::new(invalid).unwrap_err(),
            RiskError::InvalidLimits
        );
    }
}
