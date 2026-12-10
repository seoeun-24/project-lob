"""
Final presentation analysis for Project LOB.
Usage:  python final_analysis.py 2026-09-28.csv 2026-09-29.csv 2026-09-30.csv
Input:  CSVs with columns timestamp,price,qty,side (Binance aggTrades format you already use)
Output: printed tables + three PNG charts in ./final_charts/

Sections
  1. Real order-flow statistics (arrival rate, bursts, headroom vs the engine)
  2. Price clustering (round-number effect) and trade-size distribution
  3. CLOB vs AMM execution cost on the same trades (constant-product x*y=k model)
"""
import sys, os
import numpy as np
import pandas as pd
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

ENGINE_ORDERS_PER_SEC = 9.9e6          # C++ map engine on real data (bench_real median)
TICK = 0.01                            # BTCUSDT tick size used in the engine
AMM_FEE_BPS = [5, 30]                  # Uniswap-style fee tiers: 0.05% and 0.30%
POOL_TVL_USD = [10e6, 100e6, 1e9]      # hypothetical BTC/USDT pool sizes to compare
OUT = "final_charts"


def load(path):
    df = pd.read_csv(path)
    df.columns = [c.strip().lower() for c in df.columns]
    ts = pd.to_numeric(df["timestamp"], errors="coerce")
    if ts.notna().all():
        # Binance spot files are ms or µs depending on date; detect by magnitude
        unit = "us" if ts.median() > 1e14 else "ms"
        df["t"] = pd.to_datetime(ts, unit=unit, utc=True)
    else:
        df["t"] = pd.to_datetime(df["timestamp"], utc=True, format="ISO8601")
    df["side"] = df["side"].astype(str).str.lower().str[0].map({"b": "buy", "s": "sell"})
    df["notional"] = df["price"] * df["qty"]
    return df.sort_values("t", kind="stable").reset_index(drop=True)


def flow_stats(df, name):
    span = (df["t"].iloc[-1] - df["t"].iloc[0]).total_seconds()
    per_sec = df.set_index("t").resample("1s").size()
    per_ms = df.set_index("t").resample("1ms").size()
    gaps = df["t"].diff().dt.total_seconds().dropna() * 1e3  # ms
    peak = per_sec.max()
    return {
        "day": name,
        "trades": len(df),
        "span_s": round(span, 1),
        "avg_per_s": round(len(df) / span, 1),
        "peak_1s": int(peak),
        "p99_1s": int(np.percentile(per_sec, 99)),
        "max_same_ms": int(per_ms.max()),
        "pct_gap_0ms": round(100 * (gaps == 0).mean(), 1),
        "median_gap_ms": round(gaps.median(), 2),
        # burstiness B = (sd - mean)/(sd + mean): 0 = Poisson, ->1 = very bursty
        "burstiness": round((gaps.std() - gaps.mean()) / (gaps.std() + gaps.mean()), 3),
        "headroom_x": int(ENGINE_ORDERS_PER_SEC / peak),
        "buy_share_%": round(100 * (df["side"] == "buy").mean(), 1),
    }


def clustering(df):
    cents = np.round(df["price"] * 100).astype(np.int64)
    dollars = cents // 100
    return {
        "on_whole_$_%": round(100 * (cents % 100 == 0).mean(), 2),   # uniform expectation 1%
        "on_$10_%": round(100 * ((cents % 1000) == 0).mean(), 3),     # uniform expectation 0.1%
        "last_digit_0_or_5_%": round(100 * (dollars % 5 == 0).mean(), 1),  # uniform 20%
        "median_notional_$": round(df["notional"].median(), 0),
        "p99_notional_$": round(np.percentile(df["notional"], 99), 0),
        "max_notional_$": round(df["notional"].max(), 0),
    }


def amm_cost_bps(notional, tvl, fee_bps):
    # constant product, reserves split 50/50 by value; average execution premium = N / R_usd
    r_usd = tvl / 2
    return fee_bps + 1e4 * notional / r_usd


def clob_cost_bps(price):
    # lower bound: pay half of a one-tick spread (no depth data to walk the book)
    return 1e4 * (TICK / 2) / price


def main(paths):
    os.makedirs(OUT, exist_ok=True)
    days = [(os.path.basename(p).replace(".csv", ""), load(p)) for p in paths]

    print("\n== 1. Real order flow ==")
    print(pd.DataFrame([flow_stats(d, n) for n, d in days]).to_string(index=False))

    print("\n== 2. Price clustering and trade size ==")
    print(pd.DataFrame([{"day": n, **clustering(d)} for n, d in days]).to_string(index=False))

    allt = pd.concat([d for _, d in days], ignore_index=True)

    print("\n== 3. CLOB vs AMM cost per trade (bps of notional) ==")
    rows = []
    clob = clob_cost_bps(allt["price"])
    rows.append({"venue": "CLOB (half-spread, lower bound)",
                 "median": clob.median(), "p99": np.percentile(clob, 99),
                 "notional_weighted": np.average(clob, weights=allt["notional"])})
    for fee in AMM_FEE_BPS:
        for tvl in POOL_TVL_USD:
            c = amm_cost_bps(allt["notional"], tvl, fee)
            rows.append({"venue": f"AMM fee {fee}bp, TVL ${tvl/1e6:,.0f}M",
                         "median": c.median(), "p99": np.percentile(c, 99),
                         "notional_weighted": np.average(c, weights=allt["notional"])})
    tab = pd.DataFrame(rows).round(4)
    print(tab.to_string(index=False))

    # extra: total cost of the whole hour on each venue in dollars
    print("\nDollar cost of executing every trade in the sample:")
    print(f"  CLOB lower bound: ${np.sum(clob * allt['notional'] / 1e4):,.0f}")
    for fee in AMM_FEE_BPS:
        c = amm_cost_bps(allt["notional"], 100e6, fee)
        print(f"  AMM fee {fee}bp, $100M pool: ${np.sum(c * allt['notional'] / 1e4):,.0f}")

    # ---- charts ----
    n0, d0 = days[0]
    ps = d0.set_index("t").resample("1s").size()
    plt.figure(figsize=(10, 3.2))
    plt.plot(ps.index, ps.values, lw=0.7)
    plt.title(f"Trades per second, {n0}")
    plt.ylabel("trades / s")
    plt.tight_layout(); plt.savefig(f"{OUT}/1_arrivals_per_second.png", dpi=200); plt.close()

    cents = np.round(allt["price"] * 100).astype(np.int64) % 100
    plt.figure(figsize=(10, 3.2))
    plt.bar(range(100), np.bincount(cents, minlength=100) / len(cents) * 100, width=0.9)
    plt.axhline(1.0, ls="--", lw=1)
    plt.title("Share of trades by cents digit (dashed line = no clustering)")
    plt.xlabel("price cents (00 to 99)"); plt.ylabel("% of trades")
    plt.tight_layout(); plt.savefig(f"{OUT}/2_price_clustering.png", dpi=200); plt.close()

    grid = np.logspace(1, 7, 200)  # $10 to $10M trade
    plt.figure(figsize=(8, 4.5))
    plt.axhline(clob.median(), color="k", lw=1.5, label="CLOB half-spread (lower bound)")
    for tvl in POOL_TVL_USD:
        plt.plot(grid, amm_cost_bps(grid, tvl, 5), label=f"AMM 5bp fee, ${tvl/1e6:,.0f}M pool")
    for q, lab in [(50, "median trade"), (99, "p99 trade")]:
        plt.axvline(np.percentile(allt["notional"], q), ls=":", lw=1)
        plt.text(np.percentile(allt["notional"], q), 0.02, lab, rotation=90, va="bottom")
    plt.xscale("log"); plt.yscale("log")
    plt.xlabel("trade size (USD)"); plt.ylabel("execution cost (bps)")
    plt.title("Cost of the same trade: CLOB vs constant-product AMM")
    plt.legend(fontsize=8); plt.tight_layout()
    plt.savefig(f"{OUT}/3_clob_vs_amm_cost.png", dpi=200); plt.close()
    print(f"\nCharts written to ./{OUT}/")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1:])
