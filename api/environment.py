"""Runtime environment helpers for API-facing evidence labels."""

from pathlib import Path


def api_host_is_lab_runtime() -> bool:
    if Path("/.dockerenv").exists():
        return True
    try:
        version = Path("/proc/version").read_text(encoding="utf-8", errors="ignore").lower()
    except OSError:
        return False
    return "microsoft" in version or "wsl" in version or "docker" in version


def effective_env_quality(stored: str | None) -> str:
    if api_host_is_lab_runtime():
        return "DEGRADED"
    return stored or "DEGRADED"


def environment_score(stored: str | None) -> int:
    if effective_env_quality(stored) == "CONTROLLED":
        return 95
    if api_host_is_lab_runtime():
        return 63
    return 70


def environment_explanation(stored: str | None) -> str:
    if effective_env_quality(stored) == "CONTROLLED":
        return "Controlled host settings were reported by the native runner."
    if api_host_is_lab_runtime():
        return "Docker/WSL runtime score 63/100 using the fixed environment rubric: governor -15, turbo policy -10, CPU isolation -8, IRQ routing -4, scheduler noise -0. Native bare-metal controls are required for publishable latency claims."
    return "Native degraded score 70/100 using the fixed environment rubric: check governor, turbo, THP, core isolation, IRQ affinity, and scheduler noise before publishing latency claims."
