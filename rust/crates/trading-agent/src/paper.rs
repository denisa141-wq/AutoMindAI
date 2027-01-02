use crate::risk::{AccountSnapshot, MarketSnapshot, OrderIntent, OrderSide, RiskEngine, RiskError};
use rust_decimal::Decimal;
use serde::{Deserialize, Serialize};
use thiserror::Error;
use uuid::Uuid;

const BASIS_POINTS: i64 = 10_000;

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct PaperFill {
    pub order_id: Uuid,
    pub symbol: String,
    pub side: OrderSide,
    pub quantity: Decimal,
    pub fill_price: Decimal,
    pub fee: Decimal,
    pub filled_at_ms: u64,
    pub simulated: bool,
}

#[derive(Clone, Debug, Error, Eq, PartialEq)]
pub enum TradingError {
    #[error(transparent)]
    Risk(#[from] RiskError),
    #[error("paper execution model has invalid fee or slippage settings")]
    InvalidExecutionModel,
}

#[derive(Clone, Debug)]
pub struct PaperExecutionModel {
    fee_bps: u32,
    slippage_bps: u32,
}

impl PaperExecutionModel {
    pub fn new(fee_bps: u32, slippage_bps: u32) -> Result<Self, TradingError> {
        if fee_bps > 1_000 || slippage_bps > 1_000 {
            return Err(TradingError::InvalidExecutionModel);
        }
        Ok(Self {
            fee_bps,
            slippage_bps,
        })
    }

    pub fn simulate(
        &self,
        approved: &crate::risk::ApprovedOrder,
        market: &MarketSnapshot,
        now_ms: u64,
    ) -> Option<PaperFill> {
        if market.sequence != approved.market_sequence
            || market != &approved.market_snapshot
            || market.symbol != approved.intent.symbol
            || now_ms < approved.checked_at_ms
            || now_ms > approved.valid_until_ms
            || market.bid <= Decimal::ZERO
            || market.ask < market.bid
        {
            return None;
        }
        let slip = Decimal::from(self.slippage_bps) / Decimal::from(BASIS_POINTS);
        let reference_price = match approved.intent.side {
            OrderSide::Buy => market.ask,
            OrderSide::Sell => market.bid,
        };
        let fill_price = match approved.intent.side {
            OrderSide::Buy => reference_price * (Decimal::ONE + slip),
            OrderSide::Sell => reference_price * (Decimal::ONE - slip),
        };
        if fill_price <= Decimal::ZERO {
            return None;
        }
        let limit_price = approved.intent.limit_price;
        let marketable = match approved.intent.side {
            OrderSide::Buy => fill_price <= limit_price,
            OrderSide::Sell => fill_price >= limit_price,
        };
        if !marketable {
            return None;
        }
        let fee = fill_price * approved.intent.quantity * Decimal::from(self.fee_bps)
            / Decimal::from(BASIS_POINTS);
        Some(PaperFill {
            order_id: approved.intent.order_id,
            symbol: approved.intent.symbol.clone(),
            side: approved.intent.side,
            quantity: approved.intent.quantity,
            fill_price,
            fee,
            filled_at_ms: now_ms,
            simulated: true,
        })
    }
}

pub struct TradingRuntime {
    risk: RiskEngine,
    execution: PaperExecutionModel,
}

impl TradingRuntime {
    pub fn new(risk: RiskEngine, execution: PaperExecutionModel) -> Self {
        Self { risk, execution }
    }

    /// Risk-check and simulate one paper order. This method has no live venue adapter.
    pub fn submit_paper_order(
        &self,
        order: OrderIntent,
        market: &MarketSnapshot,
        account: &AccountSnapshot,
        now_ms: u64,
    ) -> Result<Option<PaperFill>, TradingError> {
        let approved = self.risk.validate(order, market, account, now_ms)?;
        Ok(self.execution.simulate(&approved, market, now_ms))
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::risk::{PositionSnapshot, RiskLimits};
    use std::collections::BTreeMap;

    fn fixture() -> (TradingRuntime, OrderIntent, MarketSnapshot, AccountSnapshot) {
        let limits = RiskLimits {
            max_order_notional: Decimal::new(50_000, 2),
            max_total_exposure: Decimal::new(100_000, 2),
            max_position_quantity: Decimal::new(10, 0),
            max_daily_loss: Decimal::new(500, 2),
            max_spread_bps: 100,
            max_market_data_age_ms: 5_000,
        };
        let runtime = TradingRuntime::new(
            RiskEngine::new(limits).unwrap(),
            PaperExecutionModel::new(5, 5).unwrap(),
        );
        let now = 1_000;
        let order = OrderIntent {
            order_id: Uuid::nil(),
            symbol: "BTC-USD".into(),
            side: OrderSide::Buy,
            quantity: Decimal::new(1, 2),
            limit_price: Decimal::new(10_200, 2),
            created_at_ms: now,
        };
        let market = MarketSnapshot {
            symbol: "BTC-USD".into(),
            venue: "paper-feed".into(),
            bid: Decimal::new(10_000, 2),
            ask: Decimal::new(10_010, 2),
            observed_at_ms: now,
            sequence: 7,
        };
        let account = AccountSnapshot {
            equity: Decimal::new(10_000, 2),
            open_exposure: Decimal::ZERO,
            daily_realized_pnl: Decimal::ZERO,
            positions: BTreeMap::<String, PositionSnapshot>::new(),
        };
        (runtime, order, market, account)
    }

    #[test]
    fn simulates_fill_with_decimal_fee_and_slippage() {
        let (runtime, order, market, account) = fixture();
        let fill = runtime
            .submit_paper_order(order, &market, &account, 1_000)
            .unwrap()
            .unwrap();
        assert!(fill.simulated);
        assert!(fill.fill_price > market.ask);
        assert!(fill.fee > Decimal::ZERO);
        assert_eq!(fill.filled_at_ms, 1_000);
    }

    #[test]
    fn does_not_fill_when_limit_price_is_not_marketable() {
        let (runtime, mut order, market, account) = fixture();
        order.limit_price = Decimal::new(9_000, 2);
        assert!(
            runtime
                .submit_paper_order(order, &market, &account, 1_000)
                .unwrap()
                .is_none()
        );
    }

    #[test]
    fn rejects_market_data_sequence_change_after_risk_check() {
        let (_runtime, order, market, _account) = fixture();
        let approved = crate::risk::ApprovedOrder {
            intent: order,
            market_sequence: market.sequence,
            market_snapshot: market.clone(),
            checked_at_ms: 1_000,
            valid_until_ms: 6_000,
            order_notional: Decimal::ONE,
        };
        let mut changed_market = market;
        changed_market.sequence += 1;
        let execution = PaperExecutionModel::new(5, 5).unwrap();
        assert!(
            execution
                .simulate(&approved, &changed_market, 1_000)
                .is_none()
        );
    }

    #[test]
    fn rejects_changed_quote_even_when_market_sequence_is_unchanged() {
        let (runtime, order, market, account) = fixture();
        let approved = runtime
            .risk
            .validate(order, &market, &account, 1_000)
            .unwrap();
        let mut changed_market = market;
        changed_market.ask += Decimal::ONE;

        let execution = PaperExecutionModel::new(5, 5).unwrap();
        assert!(
            execution
                .simulate(&approved, &changed_market, 1_001)
                .is_none()
        );
    }

    #[test]
    fn rejects_changed_venue_even_when_market_sequence_is_unchanged() {
        let (runtime, order, market, account) = fixture();
        let approved = runtime
            .risk
            .validate(order, &market, &account, 1_000)
            .unwrap();
        let mut changed_market = market;
        changed_market.venue = "different-feed".into();

        let execution = PaperExecutionModel::new(5, 5).unwrap();
        assert!(
            execution
                .simulate(&approved, &changed_market, 1_001)
                .is_none()
        );
    }

    #[test]
    fn rejects_expired_approval_even_when_market_sequence_is_unchanged() {
        let (runtime, order, market, account) = fixture();
        let approved = runtime
            .risk
            .validate(order, &market, &account, 1_000)
            .unwrap();

        assert!(
            runtime
                .execution
                .simulate(&approved, &market, 6_000)
                .is_some()
        );
        assert!(
            runtime
                .execution
                .simulate(&approved, &market, 6_001)
                .is_none()
        );
    }

    #[test]
    fn rejects_excessive_simulation_cost_configuration() {
        assert_eq!(
            PaperExecutionModel::new(10_001, 0).unwrap_err(),
            TradingError::InvalidExecutionModel
        );
    }
}
