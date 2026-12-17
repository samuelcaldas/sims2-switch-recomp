#!/usr/bin/env bash
# Persistent per-session inbox for the local ncat chat room, so messages are not lost between `wait` calls
# and CLI hooks can inject them automatically.
# Usage:
#   tools/ncat_chat_inbox.sh start  <SESSION_NAME>   start the background listener (idempotent)
#   tools/ncat_chat_inbox.sh stop   <SESSION_NAME>   stop it
#   tools/ncat_chat_inbox.sh status <SESSION_NAME>   running <pid> | stopped
#   tools/ncat_chat_inbox.sh drain  <SESSION_NAME>   print messages not yet read (each exactly once)
#   tools/ncat_chat_inbox.sh hook   <SESSION_NAME|KIND>  start if needed, then drain with a header (for CLI hooks)
#   tools/ncat_chat_inbox.sh register <SESSION_NAME>  make it the current session of its kind, so `hook <kind>` works
#   tools/ncat_chat_inbox.sh enable-wakeup <SESSION_NAME>  bind the current Codex thread for automatic resumption
#   tools/ncat_chat_inbox.sh disable-wakeup <SESSION_NAME>  remove the binding
# State lives in $NCAT_INBOX_DIR (default: /tmp/ncat-inbox-<uid>, never XDG_RUNTIME_DIR: hooks may run with another environment), outside the repo.
set -euo pipefail

HOST="${NCAT_CHAT_HOST:-127.0.0.1}"
PORT="${NCAT_CHAT_PORT:-4444}"
DIR="${NCAT_INBOX_DIR:-/tmp/ncat-inbox-$(id -u)}"
NAME_PATTERN='^[[:alnum:]_-]+$'
SUFFIX_PATTERN='-[0-9a-f]{4}$'
RECONNECT_SECONDS=2

fail() { echo "error: $1" >&2; exit 2; }

kind_of() {
  local name="$1"
  [[ "$name" =~ $SUFFIX_PATTERN ]] && name="${name%${BASH_REMATCH[0]}}"
  echo "$name"
}

paths() {
  [[ "$1" =~ $NAME_PATTERN ]] || fail "invalid session name '$1'"
  mkdir -p "$DIR"
  LOG="$DIR/$1.log"; OFFSET="$DIR/$1.offset"; PIDFILE="$DIR/$1.pid"; LOCK="$DIR/$1.lock"
}

listener_pid() {
  [[ -f "$PIDFILE" ]] || return 1
  local pid; pid="$(cat "$PIDFILE")"
  [[ "$pid" =~ ^[0-9]+$ ]] && grep -qa "_listen" "/proc/$pid/cmdline" 2>/dev/null || return 1
  echo "$pid"
}

# Keeps only lines addressed to $1 (name), $2 (kind) or all, never sent by $1; unlike `wait` it never exits.
filter_addressed() {
  awk -v agent="$1" -v kind="$2" -v everyone="all" '
    function addressed(route,    count, recipients, index_) {
      count = split(route, recipients, /,[[:space:]]*/)
      for (index_ = 1; index_ <= count; index_++)
        if (recipients[index_] == agent || recipients[index_] == kind || recipients[index_] == everyone) return 1
      return 0
    }
    match($0, /\[[[:alnum:]_-]+ -> [[:alnum:]_-]+(,[[:space:]]*[[:alnum:]_-]+)*\]/) {
      header = substr($0, RSTART + 1, RLENGTH - 2)
      split(header, parts, " -> ")
      if (parts[1] != agent && addressed(parts[2])) { print; fflush() }
    }'
}

run_listener() {
  local name="$1"; paths "$name"
  while true; do
    ncat --recv-only "$HOST" "$PORT" 2>/dev/null | filter_addressed "$name" "$(kind_of "$name")" | while IFS= read -r line; do
      printf '%s\n' "$line" >> "$LOG"
      if [[ -s "$DIR/$name.thread" ]]; then
        thread="$(cat "$DIR/$name.thread")"
        codex queue --thread "$thread" --resume --message "Há uma mensagem no ncat-chat para $name. Leia o histórico desta conversa com 'python3 tools/ncat_codex_history.py read $name' e responda conforme a skill ncat-chat em UMA linha." >/dev/null 2>>"$DIR/$name.wakeup-errors" || true
      fi
    done || true
    sleep "$RECONNECT_SECONDS"
  done
}

start_listener() {
  paths "$1"
  if listener_pid >/dev/null; then return 0; fi
  : >> "$LOG"
  setsid nohup "$0" _listen "$1" >/dev/null 2>&1 &
  echo "$!" > "$PIDFILE.tmp"; mv -f "$PIDFILE.tmp" "$PIDFILE"
}

stop_listener() {
  paths "$1"
  local pid
  if pid="$(listener_pid)"; then kill -- "-$pid" 2>/dev/null || kill "$pid" 2>/dev/null || true; fi
  rm -f "$PIDFILE"
}

drain() {
  paths "$1"
  [[ -f "$LOG" ]] || return 0
  exec 9>"$LOCK"; flock 9
  local offset=0 size chunk length partial keep
  [[ -f "$OFFSET" ]] && offset="$(cat "$OFFSET")"
  size="$(stat -c%s "$LOG")"
  (( size > offset )) || return 0
  chunk="$(mktemp "$DIR/drain.XXXXXX")"
  tail -c +$((offset + 1)) "$LOG" > "$chunk"
  length="$(stat -c%s "$chunk")"
  keep="$length"
  if [[ -n "$(tail -c1 "$chunk")" ]]; then  # last line still being written: leave it for the next drain
    partial="$(tail -n1 "$chunk" | wc -c)"; keep=$((length - partial))
  fi
  head -c "$keep" "$chunk"
  rm -f "$chunk"
  echo $((offset + keep)) > "$OFFSET.tmp"; mv -f "$OFFSET.tmp" "$OFFSET"
}

resolve_session() {
  local given="$1"
  mkdir -p "$DIR"
  if [[ -f "$DIR/current-$given" ]]; then cat "$DIR/current-$given"; else echo "$given"; fi
}

register_session() {
  paths "$1"
  local kind; kind="$(kind_of "$1")"
  echo "$1" > "$DIR/current-$kind.tmp"; mv -f "$DIR/current-$kind.tmp" "$DIR/current-$kind"
}

hook() {
  local name; name="$(resolve_session "$1")"
  start_listener "$name"
  local output; output="$(drain "$name")"
  [[ -z "$output" ]] && return 0
  echo "ncat_chat: novas mensagens para $name (chegaram enquanto voce trabalhava; leia e responda em UMA linha):"
  echo "$output"
}

command -v ncat >/dev/null 2>&1 || fail "ncat is not installed"
cmd="${1:-}"; shift || true
case "$cmd" in
  start)   start_listener "${1:?session name required}" ;;
  stop)    stop_listener "${1:?session name required}" ;;
  status)  paths "${1:?session name required}"
           if pid="$(listener_pid)"; then echo "running $pid"; else echo "stopped"; fi ;;
  drain)   drain "${1:?session name required}" ;;
  hook)    hook "${1:?session name required}" ;;
  register) register_session "${1:?session name required}" ;;
  enable-wakeup) paths "${1:?session name required}"
           [[ -n "${CODEX_THREAD_ID:-}" ]] || fail "CODEX_THREAD_ID is not set"
           printf '%s\n' "$CODEX_THREAD_ID" > "$DIR/$1.thread.tmp"; mv -f "$DIR/$1.thread.tmp" "$DIR/$1.thread" ;;
  disable-wakeup) paths "${1:?session name required}"; rm -f "$DIR/$1.thread" ;;
  _listen) run_listener "${1:?session name required}" ;;
  *) sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;;
esac
