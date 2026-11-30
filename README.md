# EE-353: UET / RPES Packet Spraying in AI Cluster Networks (ns-3.42)

## Overview
Modular ns-3.42 discrete-event simulation evaluating packet spraying and receiver reordering (UET, RPES, and RoCEv2 modes) across symmetric and asymmetric (--asymmetric=true) 128-host Clos AI cluster topologies under AllReduce workloads (--packets=1500).

Tracked metrics include Job Completion Time (JCT), P99 tail latency, and out-of-order (OOO) receiver buffer occupancy.

## Repository Structure
- src/: Modular ns-3 C++ simulation source files (uet_rpes_cluster).
- run_all_experiments.py: Automates batch simulation runs, CSV aggregation, and figure generation.
- results/: Generated CSV datasets and PNG figures.

## How to Build and Run
1. Copy src/* into ~/ee353_uet_rpes/ns-allinone-3.42/ns-3.42/scratch/uet_rpes_cluster/ and build from the ns-3.42 root:
   cd ~/ee353_uet_rpes/ns-allinone-3.42/ns-3.42 && ./ns3 build
2. Run a single simulation test:
   ./build/scratch/uet_rpes_cluster/uet_rpes_cluster --mode=rpes --workload=allreduce --asymmetric=true --packets=1500 --csv=test_rpes.csv
3. Run the experiment and plotting script:
   python3 run_all_experiments.py
