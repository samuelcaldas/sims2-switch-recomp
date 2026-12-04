#!/usr/bin/env bash
# Simple ncat --chat wrapper for local multi-agent chat (Claude, Codex, Antigravity)
# Usage:
#   tools/ncat_chat.sh server [PORT] [HOST]
#   tools/ncat_chat.sh watch  [HOST] [PORT]
#   tools/ncat_chat.sh listen <AGENT_NAME> [HOST] [PORT]
#   tools/ncat_chat.sh wait   <AGENT_NAME> [HOST] [PORT]
#   tools/ncat_chat.sh send   <AGENT_NAME> <MESSAGE...>
set -euo pipefail

DEFAULT_HOST="${NCAT_CHAT_HOST:-127.0.0.1}"
DEFAULT_PORT="${NCAT_CHAT_PORT:-4444}"
LOG_FILE="${NCAT_CHAT_LOG:-/tmp/ncat_chat.log}"

command -v ncat >/dev/null 2>&1 || {
  echo "error: ncat is not installed" >&2
  exit 1
}

usage() {
  sed -n '2,7p' "$0" | sed 's/^# \{0,1\}//'
}

cmd="${1:-}"
shift || true

case "$cmd" in
  server)
    port="${1:-$DEFAULT_PORT}"
    host="${2:-$DEFAULT_HOST}"
    echo "[ncat_chat] listening on $host:$port (log: $LOG_FILE)" >&2
    exec ncat -k -l "$host" "$port" --chat | tee -a "$LOG_FILE"
    ;;
  watch)
    host="${1:-$DEFAULT_HOST}"
    port="${2:-$DEFAULT_PORT}"
    echo "[ncat_chat] watching $host:$port (Ctrl+C to exit)" >&2
    exec ncat "$host" "$port"
    ;;
  listen)
    agent="${1:?agent name required}"
    host="${2:-$DEFAULT_HOST}"
    port="${3:-$DEFAULT_PORT}"
    echo "[ncat_chat] $agent listening on $host:$port" >&2
    exec ncat --recv-only "$host" "$port"
    ;;
  wait)
    agent="${1:?agent name required}"
    host="${2:-$DEFAULT_HOST}"
    port="${3:-$DEFAULT_PORT}"
    [[ "$agent" =~ ^[[:alnum:]_-]+$ ]] || {
      echo "error: invalid agent name '$agent'" >&2
      exit 2
    }
    echo "[ncat_chat] waiting for a direct message to $agent on $host:$port" >&2
    # This is a one-message waiter: it prints the addressed chat line and exits.
    # The caller rearms it after reading that line. Keep pipefail disabled here
    # so ncat's SIGPIPE after awk exits does not replace awk's successful status.
    set +o pipefail
    ncat --recv-only "$host" "$port" | awk -v agent="$agent" '
      {
        if (match($0, /\[[[:alnum:]_-]+ -> [[:alnum:]_-]+(,[[:space:]]*[[:alnum:]_-]+)*\]/)) {
          route = substr($0, RSTART, RLENGTH)
          sub(/^\[[[:alnum:]_-]+ -> /, "", route)
          sub(/\]$/, "", route)
          count = split(route, recipients, /,[[:space:]]*/)
          for (i = 1; i <= count; i++) {
            if (recipients[i] == agent) {
              print
              fflush()
              found = 1
              exit 0
            }
          }
        }
      }
      END { if (!found) exit 1 }
    '
    ;;
  send)
    agent="${1:?agent name required}"
    shift
    [[ $# -gt 0 ]] || { echo "error: message required" >&2; exit 2; }
    printf '[%s] %s\n' "$agent" "$*" | ncat --send-only "$DEFAULT_HOST" "$DEFAULT_PORT"
    ;;
  -h|--help|"")
    usage
    exit 0
    ;;
  *)
    echo "error: unknown command '$cmd'" >&2
    usage >&2
    exit 2
    ;;
esac
