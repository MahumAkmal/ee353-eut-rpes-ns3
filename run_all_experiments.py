import subprocess
import pandas as pd
import numpy as np
import matplotlib.pyplot as plt
import seaborn as sns

MODES = ["rocev2", "uet", "reps", "rpes"]
MODE_LABELS = {
    "rocev2": "RoCEv2 (ECMP)",
    "uet": "Standard UET",
    "reps": "REPS",
    "rpes": "UET + RPES (Proposed)"
}
PALETTE = ["#8c969e", "#5b9bd5", "#ed7d31", "#1f4e78"]

def run_ns3_batch():
    all_dfs = []
    for asym in [False, True]:
        scenario = "Asymmetric (Spine-0 Degraded)" if asym else "Symmetric Fabric"
        for mode in MODES:
            csv_name = f"trace_{mode}_{'asym' if asym else 'sym'}.csv"
            cmd = [
                "./build/scratch/uet_rpes_cluster/uet_rpes_cluster",
                f"--mode={mode}",
                "--workload=allreduce",
                f"--asymmetric={'true' if asym else 'false'}",
                "--packets=1500",
                f"--csv={csv_name}",
            ]
            print(f"[RUNNING] {scenario} | Protocol: {MODE_LABELS[mode]}...")
            subprocess.run(cmd, check=True)
            df = pd.read_csv(csv_name)
            df["Scenario"] = scenario
            df["Protocol"] = MODE_LABELS[mode]
            all_dfs.append(df)
    combined = pd.concat(all_dfs, ignore_index=True)
    combined.to_csv("master_experiment_results.csv", index=False)
    print("\n[SUCCESS] All simulations complete! Master dataset saved to 'master_experiment_results.csv'.")
    return combined

def generate_publication_plots(df):
    sns.set_theme(style="whitegrid", context="paper", font_scale=1.2)

    plt.figure(figsize=(10, 5.5))
    sns.barplot(
        data=df, x="Scenario", y="JCT_ms", hue="Protocol",
        palette=PALETTE, errorbar="sd", capsize=0.08
    )
    plt.title("AI All-Reduce Job Completion Time (128 Hosts, 16 Leaves, 4 Spines)", fontweight="bold")
    plt.ylabel("Average Job Completion Time (ms) [Lower is Better]", fontweight="bold")
    plt.xlabel("")
    plt.legend(title="Transport Protocol", frameon=True)
    plt.tight_layout()
    plt.savefig("fig1_jct_comparison.png", dpi=300)
    plt.close()

    plt.figure(figsize=(10, 5.5))
    sns.barplot(
        data=df, x="Scenario", y="P99_RTT_us", hue="Protocol",
        palette=PALETTE, errorbar="sd", capsize=0.08
    )
    plt.title("99th Percentile (P99) Tail Latency under Collective Traffic Bursts", fontweight="bold")
    plt.ylabel("P99 Packet RTT (us) [Lower is Better]", fontweight="bold")
    plt.xlabel("")
    plt.legend(title="Transport Protocol", frameon=True)
    plt.tight_layout()
    plt.savefig("fig2_p99_tail_latency.png", dpi=300)
    plt.close()

    asym_df = df[df["Asymmetric"] == 1]
    plt.figure(figsize=(9, 5))
    sns.barplot(
        data=asym_df, x="Protocol", y="OOO_Occupancy_Pct",
        palette=PALETTE, errorbar="sd", capsize=0.1
    )
    plt.axhline(100, color="red", linestyle="--", linewidth=1.2, label="OOO Window Exhaustion Limit (100%)")
    plt.title("Peak Receiver RUD Out-of-Order (OOO) Window Occupancy (Asymmetric Fabric)", fontweight="bold")
    plt.ylabel("Peak OOO Buffer Occupancy (%) [Lower is Better]", fontweight="bold")
    plt.xlabel("")
    plt.legend()
    plt.tight_layout()
    plt.savefig("fig3_ooo_buffer_occupancy.png", dpi=300)
    plt.close()

    plt.figure(figsize=(9, 5))
    for idx, mode in enumerate(MODES):
        label = MODE_LABELS[mode]
        subset = np.sort(asym_df[asym_df["Protocol"] == label]["JCT_ms"].values)
        cdf = np.arange(1, len(subset) + 1) / len(subset)
        plt.plot(subset, cdf, label=label, color=PALETTE[idx], linewidth=2.4)
    plt.title("Empirical CDF of Flow Completion Times under Path Asymmetry", fontweight="bold")
    plt.xlabel("Flow Completion Time (ms)", fontweight="bold")
    plt.ylabel("Cumulative Probability (CDF)", fontweight="bold")
    plt.legend(frameon=True)
    plt.tight_layout()
    plt.savefig("fig4_jct_cdf.png", dpi=300)
    plt.close()

    summary = df.groupby(["Scenario", "Protocol"])[["JCT_ms", "P99_RTT_us", "OOO_Occupancy_Pct"]].mean().round(2)
    print("\n=== SUMMARY TABLE FOR MILESTONE & FINAL REPORTS ===")
    print(summary.to_string())
    summary.to_csv("summary_table_for_report.csv")

if __name__ == "__main__":
    data = run_ns3_batch()
    generate_publication_plots(data)
