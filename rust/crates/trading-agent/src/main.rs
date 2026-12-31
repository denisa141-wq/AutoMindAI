use automindai_agent_runtime::LocalAgentNetwork;
use automindai_trading_agent::{
    AccountSnapshot, MarketSnapshot, OrderIntent, OrderSide, PaperExecutionModel, RiskEngine,
    RiskLimits, TradingRuntime,
};
use rust_decimal::Decimal;
use std::collections::BTreeMap;
use std::time::Duration;
use uuid::Uuid;

fn main() {
    let args = std::env::args().skip(1).collect::<Vec<_>>();
    match args.first().map(String::as_str) {
        Some("--self-check") => run_self_check(),
        Some("--discover-once") => run_discovery(),
        Some("--help") | Some("-h") => print_help(),
        Some(other) => {
            eprintln!("Unknown option: {other}");
            print_help();
            std::process::exit(2);
        }
        None => {
            println!("AutoMindAI Trading Agent: PAPER-ONLY foundation");
            println!("Live exchange execution is not implemented or enabled.");
            run_discovery();
        }
    }
}

fn print_help() {
    println!("AutoMindAI Trading Agent");
    println!("  --self-check       Run a deterministic paper-trading self-check");
    println!("  --discover-once    Find local AutoMindAI services via mDNS");
    println!("Default startup performs bounded local discovery; it never places live orders.");
}

fn run_discovery() {
    match LocalAgentNetwork::start() {
        Ok(network) => {
            let peers = network.discover_for(Duration::from_secs(3));
            if peers.is_empty() {
                println!("Local discovery: no AutoMindAI service advertisements found.");
                println!("This does not mean the core is absent: mDNS is local-network only.");
                return;
            }
            for peer in peers {
                let trust_state = if peer.identity_conflict {
                    "REJECTED_DUPLICATE_ID"
                } else {
                    "PAIRING_REQUIRED"
                };
                println!(
                    "Found device={} role={} endpoint=wss://{}:{}{} trust={}",
                    peer.advertisement.device_id,
                    peer.advertisement.role.as_str(),
                    peer.host,
                    peer.port,
                    peer.advertisement.endpoint_path,
                    trust_state
                );
                println!(
                    "  capabilities={}",
                    peer.advertisement.capabilities.join(",")
                );
                println!(
                    "  TLS fingerprint must be matched against the trusted-device registry before connecting."
                );
            }
        }
        Err(error) => {
            eprintln!("Local discovery unavailable: {error}");
            eprintln!("Agent remains available in local paper-only mode.");
        }
    }
}

fn run_self_check() {
    let limits = RiskLimits {
        max_order_notional: Decimal::new(5_000, 2),
        max_total_exposure: Decimal::new(10_000, 2),
        max_position_quantity: Decimal::new(10, 0),
        max_daily_loss: Decimal::new(500, 2),
        max_spread_bps: 100,
        max_market_data_age_ms: 5_000,
    };
    let risk = RiskEngine::new(limits).expect("static risk limits must be valid");
    let runtime = TradingRuntime::new(
        risk,
        PaperExecutionModel::new(5, 5).expect("static paper costs must be valid"),
    );
    let now = 1_800_000_000_000_u64;
    let market = MarketSnapshot {
        symbol: "BTC-USD".into(),
        venue: "synthetic-paper-feed".into(),
        bid: Decimal::new(10_000, 2),
        ask: Decimal::new(10_010, 2),
        observed_at_ms: now,
        sequence: 1,
    };
    let account = AccountSnapshot {
        equity: Decimal::new(20_000, 2),
        open_exposure: Decimal::ZERO,
        daily_realized_pnl: Decimal::ZERO,
        positions: BTreeMap::new(),
    };
    let order = OrderIntent {
        order_id: Uuid::new_v4(),
        symbol: "BTC-USD".into(),
        side: OrderSide::Buy,
        quantity: Decimal::new(1, 2),
        limit_price: Decimal::new(10_200, 2),
        created_at_ms: now,
    };
    match runtime.submit_paper_order(order, &market, &account, now) {
        Ok(Some(fill)) => println!(
            "SELF-CHECK PASSED: simulated={} symbol={} qty={} fill={} fee={}",
            fill.simulated, fill.symbol, fill.quantity, fill.fill_price, fill.fee
        ),
        Ok(None) => {
            eprintln!("SELF-CHECK FAILED: order was not marketable");
            std::process::exit(1);
        }
        Err(error) => {
            eprintln!("SELF-CHECK FAILED: {error}");
            std::process::exit(1);
        }
    }
}
