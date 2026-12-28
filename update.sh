#!/usr/bin/env bash
# Safe, one-command updater for an already-cloned KDE-gesture-plugin repository.
# Fetches the latest changes from GitHub, rebuilds, and reinstalls to ~/.local/.
# Never requires root/sudo.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

FORCE_REBUILD=0
RUN_TESTS=0
SKIP_CACHE_CLEAR=0

if [[ -t 1 && -z "${NO_COLOR:-}" ]]; then
    C_RESET=$'\033[0m'
    C_BOLD=$'\033[1m'
    C_GREEN=$'\033[32m'
    C_YELLOW=$'\033[33m'
    C_RED=$'\033[31m'
    C_CYAN=$'\033[36m'
else
    C_RESET=""
    C_BOLD=""
    C_GREEN=""
    C_YELLOW=""
    C_RED=""
    C_CYAN=""
fi

log()  { printf '%s[KDE-gesture-plugin]%s %s\n' "$C_CYAN" "$C_RESET" "$*"; }
warn() { printf '%s[KDE-gesture-plugin] WARNING:%s %s\n' "$C_YELLOW" "$C_RESET" "$*" >&2; }
err()  { printf '%s[KDE-gesture-plugin] ERROR:%s %s\n' "$C_RED" "$C_RESET" "$*" >&2; }

usage() {
    cat <<'EOF'
Usage: ./update.sh [OPTIONS]

Fetches updates from origin, fast-forward pulls if new commits exist, and
rebuilds/reinstalls KDE-gesture-plugin to ~/.local/ via ./install.sh.

Options:
  --rebuild            Rebuild and reinstall even if git is already up to date
                       (useful right after your distro upgrades KWin)
  --test               Run automated unit tests (CTest) during install
  --skip-cache-clear   Do not clear ~/.cache/kwin/qmlcache/
  --help, -h           Show this help message
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --rebuild)
            FORCE_REBUILD=1
            ;;
        --test)
            RUN_TESTS=1
            ;;
        --skip-cache-clear)
            SKIP_CACHE_CLEAR=1
            ;;
        --help|-h)
            usage
            exit 0
            ;;
        *)
            err "Unknown option: $1"
            usage
            exit 1
            ;;
    esac
    shift
done

if [[ "${EUID}" -eq 0 ]]; then
    warn "Run ./update.sh as your normal user (without sudo)."
fi

if ! command -v git >/dev/null 2>&1; then
    err "git is not installed."
    exit 1
fi

if ! git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    err "${SCRIPT_DIR} is not a Git repository."
    exit 1
fi

BRANCH="$(git rev-parse --abbrev-ref HEAD)"
if [[ "$BRANCH" == "HEAD" ]]; then
    err "Repository is in detached HEAD state. Switch to a branch (e.g. 'git checkout main') first."
    exit 1
fi

if ! git remote get-url origin >/dev/null 2>&1; then
    err "No 'origin' remote configured. Clone from GitHub or add origin first."
    exit 1
fi

# Guard against overwriting uncommitted local edits
if ! git diff --quiet || ! git diff --cached --quiet; then
    err "You have uncommitted local changes in ${SCRIPT_DIR}."
    err "Save or discard them first, then run ./update.sh again:"
    printf '  git status\n  git stash   # temporarily save changes\n' >&2
    exit 1
fi

OLD_REV="$(git rev-parse --short HEAD)"
log "Checking for updates on branch '${BRANCH}' (current: ${OLD_REV})..."
git fetch origin "$BRANCH"

REMOTE_REF="origin/${BRANCH}"
LOCAL_HASH="$(git rev-parse HEAD)"
REMOTE_HASH="$(git rev-parse "$REMOTE_REF")"

NEED_INSTALL="$FORCE_REBUILD"
KWIN_MISMATCH=0

if [[ "$LOCAL_HASH" != "$REMOTE_HASH" ]]; then
    # Verify fast-forward is possible
    if ! git merge-base --is-ancestor "$LOCAL_HASH" "$REMOTE_HASH"; then
        err "Local branch '${BRANCH}' has diverged from ${REMOTE_REF}."
        err "Resolve with 'git pull --rebase origin ${BRANCH}' (or inspect with 'git status')."
        exit 1
    fi

    log "New updates found:"
    git log --oneline "${LOCAL_HASH}..${REMOTE_HASH}" | sed 's/^/  - /'
    log "Pulling updates..."
    git pull --ff-only origin "$BRANCH"
    NEED_INSTALL=1
else
    log "Git repository is already up to date (${OLD_REV})."
fi

# Detect KWin version upgrade so native kde_gesture_override.so is rebuilt automatically.
if [[ "$NEED_INSTALL" -eq 0 ]] && command -v kwin_wayland >/dev/null 2>&1; then
    LIVE_KWIN="$(kwin_wayland --version 2>/dev/null | awk '{print $2}' || true)"
    OVERRIDE_SO=""
    for p in "${HOME}/.local/lib/plugins" "${HOME}/.local/lib64/plugins" "${HOME}/.local"/lib/*-linux-gnu/plugins; do
        if [[ -f "${p}/kwin/plugins/kde_gesture_override.so" ]]; then
            OVERRIDE_SO="${p}/kwin/plugins/kde_gesture_override.so"
            break
        fi
    done
    if [[ -n "$OVERRIDE_SO" && -n "$LIVE_KWIN" ]] && command -v strings >/dev/null 2>&1; then
        BUILT_KWIN="$(strings "$OVERRIDE_SO" | sed -n 's/.*org\.kde\.kwin\.PluginFactoryInterface\([0-9][0-9.]*\).*/\1/p' | head -n1 || true)"
        if [[ -n "$BUILT_KWIN" && "$LIVE_KWIN" != "$BUILT_KWIN" ]]; then
            warn "Detected KWin upgrade (${BUILT_KWIN} -> ${LIVE_KWIN}). Rebuilding native plugin..."
            NEED_INSTALL=1
            KWIN_MISMATCH=1
        fi
    fi
fi

if [[ "$NEED_INSTALL" -eq 0 ]]; then
    log "Nothing to rebuild. Use './update.sh --rebuild' to force a reinstall."
    exit 0
fi

INSTALL_ARGS=(--install)
[[ "$RUN_TESTS" -eq 1 ]] && INSTALL_ARGS+=(--test)
[[ "$SKIP_CACHE_CLEAR" -eq 1 ]] && INSTALL_ARGS+=(--skip-cache-clear)

log "Running ./install.sh ${INSTALL_ARGS[*]}..."
"${SCRIPT_DIR}/install.sh" "${INSTALL_ARGS[@]}"

NEW_REV="$(git rev-parse --short HEAD)"
printf '\n%s%s[KDE-gesture-plugin] Update complete!%s\n' "$C_GREEN" "$C_BOLD" "$C_RESET"
if [[ "$OLD_REV" != "$NEW_REV" ]]; then
    log "Updated: ${OLD_REV} -> ${NEW_REV}"
elif [[ "$KWIN_MISMATCH" -eq 1 ]]; then
    log "Rebuilt for new KWin version (${NEW_REV})."
else
    log "Reinstalled (${NEW_REV})."
fi
log "Reopen System Settings to see UI changes, and log out/in once if the native plugin or QML changed."
