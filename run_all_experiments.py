import argparse
from pathlib import Path
import subprocess
import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
import seaborn as sns

MODES = ["rocev2", "uet", "reps", "rpes"]
MODE_LABELS = {
    "rocev2": "RoCEv2 (ECMP)",
    "uet": "Standard UET",
    "reps": "REPS",
    "rpes": "UET + RPES (Proposed)",
}
SCENARIO_ORDER = [
    "Symmetric Fabric",
    "Asymmetric (Spine-0 Degraded)",
]
PROTOCOL_ORDER = [
    "RoCEv2 (ECMP)",
    "Standard UET",
    "REPS",
    "UET + RPES (Proposed)",
]
PALETTE = ["#8c969e", "#5b9bd5", "#ed7d31", "#1f4e78"]
NS3_REL_BIN = Path("build/scratch/uet_rpes_cluster/uet_rpes_cluster")


def _find_ns3_binary(ns3_dir: Path | None = None) -> tuple[Path, Path]:
    candidates = []
    if ns3_dir is not None:
        candidates.append((ns3_dir, ns3_dir / NS3_REL_BIN))

    cwd = Path.cwd()
    candidates.extend([
        (cwd, cwd / NS3_REL_BIN),
        (
            cwd.parent / "ns-allinone-3.42/ns-3.42",
            cwd.parent / "ns-allinone-3.42/ns-3.42" / NS3_REL_BIN,
        ),
        (
            Path.home() / "ee353_uet_rpes/ns-allinone-3.42/ns-3.42",
            Path.home() / "ee353_uet_rpes/ns-allinone-3.42/ns-3.42" / NS3_REL_BIN,
        ),
    ])

    for workdir, bin_path in candidates:
        if bin_path.is_file():
            return workdir, bin_path.resolve()

    raise FileNotFoundError(
        f"Could not find '{NS3_REL_BIN}'. Run from the ns-3.42 root directory or pass --ns3-dir /path/to/ns-3.42."
    )


def run_ns3_batch(output_dir: Path = Path("."), ns3_dir: Path | None = None):
    output_dir.mkdir(parents=True, exist_ok=True)
    ns3_workdir, bin_path = _find_ns3_binary(ns3_dir)
    all_dfs = []
    for asym in [False, True]:
        scenario = "Asymmetric (Spine-0 Degraded)" if asym else "Symmetric Fabric"
        for mode in MODES:
            csv_name = (output_dir / f"trace_{mode}_{'asym' if asym else 'sym'}.csv").resolve()
            cmd = [
                str(bin_path),
                f"--mode={mode}",
                "--workload=allreduce",
                f"--asymmetric={'true' if asym else 'false'}",
                "--packets=1500",
                f"--csv={csv_name}",
            ]
            print(f"[RUNNING] {scenario} | Protocol: {MODE_LABELS[mode]}...")
            subprocess.run(cmd, cwd=ns3_workdir, check=True)
            df = pd.read_csv(csv_name)
            df["Scenario"] = scenario
            df["Protocol"] = MODE_LABELS[mode]
            all_dfs.append(df)

    combined = pd.concat(all_dfs, ignore_index=True)
    master_path = output_dir / "master_experiment_results.csv"
    combined.to_csv(master_path, index=False)
    print(f"\n[SUCCESS] All simulations complete! Master dataset saved to '{master_path}'.")
    return combined


def _grouped_bar_with_clamped_sd(
    ax,
    data: pd.DataFrame,
    x_col: str,
    y_col: str,
    x_order: list,
    hue_col: str | None = None,
    hue_order: list | None = None,
    min_val: float | None = None,
    max_val: float | None = None,
    capsize: float = 0.08,
):
    if hue_col is None:
        stats = (
            data.groupby(x_col)[y_col]
            .agg(["mean", "std"])
            .reindex(x_order)
        )
        stats["std"] = stats["std"].fillna(0.0)
        x_pos = np.arange(len(x_order))
        means = stats["mean"].to_numpy(dtype=float)
        sds = stats["std"].to_numpy(dtype=float)

        low_err = sds.copy()
        high_err = sds.copy()
        if min_val is not None:
            low_err = np.minimum(low_err, np.maximum(0.0, means - min_val))
        if max_val is not None:
            high_err = np.minimum(high_err, np.maximum(0.0, max_val - means))

        ax.bar(
            x_pos,
            means,
            width=0.6,
            color=PALETTE[: len(x_order)],
            edgecolor="white",
            linewidth=0.8,
            zorder=2,
        )
        ax.errorbar(
            x_pos,
            means,
            yerr=np.vstack([low_err, high_err]),
            fmt="none",
            ecolor="#222222",
            elinewidth=1.2,
            capsize=capsize * 50,
            capthick=1.2,
            zorder=3,
        )
        ax.set_xticks(x_pos)
        ax.set_xticklabels(x_order)
    else:
        hue_order = hue_order or PROTOCOL_ORDER
        n_hues = len(hue_order)
        group_width = 0.76
        bar_width = group_width / n_hues
        x_base = np.arange(len(x_order))

        for h_idx, h_val in enumerate(hue_order):
            sub = data[data[hue_col] == h_val]
            stats = sub.groupby(x_col)[y_col].agg(["mean", "std"]).reindex(x_order)
            stats["std"] = stats["std"].fillna(0.0)
            means = stats["mean"].to_numpy(dtype=float)
            sds = stats["std"].to_numpy(dtype=float)

            low_err = sds.copy()
            high_err = sds.copy()
            if min_val is not None:
                low_err = np.minimum(low_err, np.maximum(0.0, means - min_val))
            if max_val is not None:
                high_err = np.minimum(high_err, np.maximum(0.0, max_val - means))

            offsets = (h_idx - (n_hues - 1) / 2.0) * bar_width
            pos = x_base + offsets

            ax.bar(
                pos,
                means,
                width=bar_width * 0.92,
                label=h_val,
                color=PALETTE[h_idx % len(PALETTE)],
                edgecolor="white",
                linewidth=0.8,
                zorder=2,
            )
            ax.errorbar(
                pos,
                means,
                yerr=np.vstack([low_err, high_err]),
                fmt="none",
                ecolor="#222222",
                elinewidth=1.1,
                capsize=capsize * 50,
                capthick=1.1,
                zorder=3,
            )

        ax.set_xticks(x_base)
        ax.set_xticklabels(x_order)
        ax.legend(title="Transport Protocol", frameon=True)


def generate_publication_plots(df: pd.DataFrame, output_dir: Path = Path(".")):
    output_dir.mkdir(parents=True, exist_ok=True)
    sns.set_theme(style="whitegrid", context="paper", font_scale=1.2)

    fig, ax = plt.subplots(figsize=(10, 5.5))
    _grouped_bar_with_clamped_sd(
        ax,
        df,
        x_col="Scenario",
        y_col="JCT_ms",
        x_order=SCENARIO_ORDER,
        hue_col="Protocol",
        hue_order=PROTOCOL_ORDER,
        min_val=0.0,
        capsize=0.08,
    )
    ax.set_ylim(bottom=0)
    ax.set_title("AI All-Reduce Job Completion Time (128 Hosts, 16 Leaves, 4 Spines)", fontweight="bold")
    ax.set_ylabel("Average Job Completion Time (ms) [Lower is Better]", fontweight="bold")
    ax.set_xlabel("")
    fig.tight_layout()
    fig.savefig(output_dir / "fig1_jct_comparison.png", dpi=300)
    plt.close(fig)

    fig, ax = plt.subplots(figsize=(10, 5.5))
    _grouped_bar_with_clamped_sd(
        ax,
        df,
        x_col="Scenario",
        y_col="P99_RTT_us",
        x_order=SCENARIO_ORDER,
        hue_col="Protocol",
        hue_order=PROTOCOL_ORDER,
        min_val=0.0,
        capsize=0.08,
    )
    ax.set_ylim(bottom=0)
    ax.set_title("99th Percentile (P99) Tail Latency under Collective Traffic Bursts", fontweight="bold")
    ax.set_ylabel("P99 Packet RTT (us) [Lower is Better]", fontweight="bold")
    ax.set_xlabel("")
    fig.tight_layout()
    fig.savefig(output_dir / "fig2_p99_tail_latency.png", dpi=300)
    plt.close(fig)

    asym_df = df[df["Asymmetric"] == 1]
    fig, ax = plt.subplots(figsize=(9, 5))
    _grouped_bar_with_clamped_sd(
        ax,
        asym_df,
        x_col="Protocol",
        y_col="OOO_Occupancy_Pct",
        x_order=PROTOCOL_ORDER,
        hue_col=None,
        min_val=0.0,
        max_val=100.0,
        capsize=0.1,
    )
    ax.axhline(100, color="red", linestyle="--", linewidth=1.2, label="OOO Window Exhaustion Limit (100%)", zorder=4)
    ax.set_ylim(0, 112)
    ax.set_title("Peak Receiver RUD Out-of-Order (OOO) Window Occupancy (Asymmetric Fabric)", fontweight="bold")
    ax.set_ylabel("Peak OOO Buffer Occupancy (%) [Lower is Better]", fontweight="bold")
    ax.set_xlabel("")
    ax.legend(frameon=True)
    fig.tight_layout()
    fig.savefig(output_dir / "fig3_ooo_buffer_occupancy.png", dpi=300)
    plt.close(fig)

    fig, ax = plt.subplots(figsize=(9, 5))
    for idx, mode in enumerate(MODES):
        label = MODE_LABELS[mode]
        subset = np.sort(asym_df[asym_df["Protocol"] == label]["JCT_ms"].to_numpy())
        if len(subset) > 0:
            cdf = np.arange(1, len(subset) + 1) / len(subset)
            ax.plot(subset, cdf, label=label, color=PALETTE[idx], linewidth=2.4)
    ax.set_title("Empirical CDF of Flow Completion Times under Path Asymmetry", fontweight="bold")
    ax.set_xlabel("Flow Completion Time (ms)", fontweight="bold")
    ax.set_ylabel("Cumulative Probability (CDF)", fontweight="bold")
    ax.legend(frameon=True)
    fig.tight_layout()
    fig.savefig(output_dir / "fig4_jct_cdf.png", dpi=300)
    plt.close(fig)

    summary = (
        df.groupby(["Scenario", "Protocol"])[["JCT_ms", "P99_RTT_us", "OOO_Occupancy_Pct"]]
        .mean()
        .round(2)
    )
    print("\n=== SUMMARY TABLE FOR MILESTONE & FINAL REPORTS ===")
    print(summary.to_string())
    summary.to_csv(output_dir / "summary_table_for_report.csv")


def _locate_existing_master_csv() -> Path | None:
    for candidate in [Path("results/master_experiment_results.csv"), Path("master_experiment_results.csv")]:
        if candidate.exists():
            return candidate
    return None


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--run-sim", action="store_true", help="Run ns-3 batch simulations instead of using existing CSV")
    parser.add_argument("--ns3-dir", type=Path, default=None, help="Path to ns-3.42 root directory")
    args = parser.parse_args()

    existing_csv = _locate_existing_master_csv()
    if args.run_sim:
        data = run_ns3_batch(Path("."), ns3_dir=args.ns3_dir)
        generate_publication_plots(data, Path("."))
    elif existing_csv is not None:
        print(f"[INFO] Loading existing results from '{existing_csv}'...")
        data = pd.read_csv(existing_csv)
        generate_publication_plots(data, existing_csv.parent)
    else:
        raise FileNotFoundError(
            "Could not find 'results/master_experiment_results.csv' or 'master_experiment_results.csv'. "
            "Pass --run-sim from the ns-3.42 root directory (or with --ns3-dir) to run simulations."
        )
