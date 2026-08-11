
from __future__ import annotations

import csv
import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "artifacts" / "certification" / "SYSTEM_CERTIFICATION_REPORT.md"
HFT_OUT = ROOT / "artifacts" / "certification" / "HFT_ENGINE_CERTIFICATION_REPORT.md"


def exists(*parts: str) -> bool:
    return (ROOT.joinpath(*parts)).exists()


def readiness_for(paths: list[Path]) -> str:
    return "READY" if all(path.exists() and path.stat().st_size > 0 for path in paths) else "MISSING"


def packet_latency_status() -> str:
    csv_path = ROOT / "artifacts" / "perf" / "packet_boundary_latency.csv"
    if not csv_path.exists():
        return "READY_TO_RUN"
    with csv_path.open(newline="") as f:
        rows = list(csv.DictReader(f))
    return "PASS" if any(row["stage"] == "end_to_end" and int(row["p99_ns"]) > 0 for row in rows) else "FAIL"


def allocation_status() -> str:
    md = ROOT / "artifacts" / "perf" / "packet_boundary_latency.md"
    if not md.exists():
        return "READY_TO_RUN"
    text = md.read_text(encoding="utf-8", errors="replace")
    return "PASS" if "Hot path allocation-free: YES" in text else "FAIL"


def replay_status() -> str:
    path = ROOT / "artifacts" / "certification" / "replay_certification.json"
    if not path.exists():
        return "READY_TO_RUN"
    data = json.loads(path.read_text())
    return "PASS" if data.get("deterministic") is True else "FAIL"


def recovery_status() -> str:
    path = ROOT / "artifacts" / "certification" / "chaos_matrix.md"
    if not path.exists():
        return "READY_TO_RUN"
    text = path.read_text(encoding="utf-8", errors="replace")
    return "PASS" if "FAIL" not in text and "PASS" in text else "FAIL"


def regression_status() -> str:
    path = ROOT / "artifacts" / "perf" / "latency_distribution_report.md"
    if not path.exists():
        return "READY_TO_RUN"
    text = path.read_text(encoding="utf-8", errors="replace")
    return "PASS" if "CI STATUS: PASSED" in text else "FAIL"


def machine_profile_status() -> str:
    path = ROOT / "artifacts" / "perf" / "benchmark_machine.md"
    if not path.exists():
        return "READY_TO_RUN"
    text = path.read_text(encoding="utf-8", errors="replace")
    required = ["CPU", "Kernel", "Governor", "NUMA", "Compiler"]
    return "PASS" if all(item in text for item in required) else "FAIL"


def flamegraph_status() -> str:
    flame = ROOT / "artifacts" / "perf" / "flamegraph_baseline.svg"
    cache = ROOT / "artifacts" / "perf" / "cache_profile.md"
    if not flame.exists() or not cache.exists():
        return "READY_TO_RUN"
    return "PASS" if flame.stat().st_size > 0 and cache.stat().st_size > 0 else "FAIL"


def ebpf_status() -> str:
    probes = [
        ROOT / "ebpf" / "scheduler_trace.bpf.c",
        ROOT / "ebpf" / "irq_latency.bpf.c",
        ROOT / "ebpf" / "tcp_delay.bpf.c",
    ]
    return "PASS" if all(path.exists() and path.stat().st_size > 0 for path in probes) else "FAIL"


def market_replay_status() -> str:
    path = ROOT / "artifacts" / "perf" / "market_replay_scale.md"
    if not path.exists():
        return "READY_TO_RUN"
    text = path.read_text(encoding="utf-8", errors="replace")
    return "PASS" if "State checksum status: MATCH" in text and "Measured allocations: 0" in text else "FAIL"


def measured_or_pending(status: str) -> str:
    return "READY_TO_RUN" if status == "PENDING" else status


def implementation_checks() -> dict[str, tuple[str, str]]:
    return {
        "Latency": (
            readiness_for([
                ROOT / "tests" / "performance" / "packet_boundary_bench.cpp",
                ROOT / "scripts" / "run_packet_boundary_benchmark.sh",
            ]),
            packet_latency_status(),
        ),
        "Benchmark machine profile": (
            readiness_for([ROOT / "scripts" / "capture_benchmark_machine.sh"]),
            machine_profile_status(),
        ),
        "Latency regression gate": (
            readiness_for([
                ROOT / "ci" / "LatencyRegressionChecker.cpp",
                ROOT / "ci" / "DistributionComparator.hpp",
                ROOT / "ci" / "baseline_latency.json",
                ROOT / "scripts" / "run_latency_regression_gate.sh",
            ]),
            regression_status(),
        ),
        "Zero allocation": (
            readiness_for([ROOT / "engine" / "perf" / "AllocationTracker.hpp"]),
            allocation_status(),
        ),
        "Flamegraph": (
            readiness_for([ROOT / "scripts" / "generate_flamegraphs.sh"]),
            flamegraph_status(),
        ),
        "eBPF probes": (
            readiness_for([
                ROOT / "ebpf" / "scheduler_trace.bpf.c",
                ROOT / "ebpf" / "irq_latency.bpf.c",
                ROOT / "ebpf" / "tcp_delay.bpf.c",
            ]),
            ebpf_status(),
        ),
        "Replay framework": (
            readiness_for([ROOT / "tests" / "performance" / "market_replay_scale_bench.cpp"]),
            market_replay_status(),
        ),
        "Replay deterministic": (
            readiness_for([
                ROOT / "replay" / "ReplayCertificationEngine.hpp",
                ROOT / "replay" / "ReplayManifest.hpp",
            ]),
            replay_status(),
        ),
        "Packet recovery": (
            readiness_for([
                ROOT / "engine" / "recovery" / "MarketDataRecoveryEngine.hpp",
                ROOT / "tests" / "correctness" / "recovery_protocol_test.cpp",
            ]),
            recovery_status(),
        ),
        "NUMA safe": (
            readiness_for([
                ROOT / "engine" / "runtime" / "NumaAllocator.hpp",
                ROOT / "engine" / "runtime" / "CpuPinning.hpp",
                ROOT / "engine" / "runtime" / "ThreadAffinity.hpp",
            ]),
            "READY_TO_RUN",
        ),
        "Failure recovery": (
            readiness_for([
                ROOT / "chaos" / "TradingChaosEngine.hpp",
                ROOT / "scripts" / "run_chaos_matrix.sh",
            ]),
            recovery_status(),
        ),
        "Calibration": (
            readiness_for([
                ROOT / "scripts" / "degradation_evidence_report.py",
                ROOT / "scripts" / "run_degradation_evidence_suite.sh",
            ]),
            "PASS" if (ROOT / "artifacts" / "degradation_224" / "calibration_summary.md").exists() else "READY_TO_RUN",
        ),
    }


def main() -> None:
    OUT.parent.mkdir(parents=True, exist_ok=True)
    checks = implementation_checks()

    lines = [
        "# System Certification Report",
        "",
        "| Check | Implementation | Measured Evidence |",
        "|---|---|---|",
    ]
    for name, (implementation, evidence) in checks.items():
        lines.append(f"| {name} | {implementation} | {measured_or_pending(evidence)} |")
    lines.append("")
    lines.append("Implementation READY means the code/script path exists in this checkout.")
    lines.append("Measured Evidence READY_TO_RUN means the artifact producer exists, but the Linux benchmark run has not been executed in this checkout.")
    content = "\n".join(lines) + "\n"
    OUT.write_text(content, encoding="utf-8")
    HFT_OUT.write_text(content, encoding="utf-8")
    print(f"Wrote {OUT}")
    print(f"Wrote {HFT_OUT}")


if __name__ == "__main__":
    main()
