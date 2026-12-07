#!/bin/sh
# Sends points.json to the node, waits for the pixel art, and saves it as grid.txt.
# Progress goes to state.txt: "sending", "waiting <seconds>", "done", or "error <why>".
#
# Built for a weak Wi-Fi connection: everything is small (the upload and the art are gzipped, a few hundred
# bytes each), a stalled connection is abandoned after a few seconds and tried again, a retried upload is
# recognised by the node (X-Request-Id) so it never starts the drawing twice, and the wait for the art is one
# long request that the node answers the moment the art is ready, not a poll every couple of seconds.
#
# The app starts this as "sh send.sh <run id>" and writes the same id to run.txt. Only the newest run may touch
# state.txt and grid.txt: if the app moved on (a new drawing, a relaunch), an old run that is still waiting for its
# art notices that run.txt changed and quits quietly, so its art can never land on somebody else's drawing.
cd "$(dirname "$0")"
RUN="${1:-manual}"
SERVER=http://127.0.0.1:8765
TOKEN=
[ -f server.conf ] && . ./server.conf
CURL="curl -s --connect-timeout 5 -H X-Token:$TOKEN"
MINE="points.$RUN.gz grid.$RUN.gz grid.$RUN.txt"

current() { [ "$RUN" = manual ] || [ "$(cat run.txt 2>/dev/null)" = "$RUN" ]; }
say() { current && echo "$1" > state.txt; }
leave() { rm -f $MINE; exit "${1:-0}"; }          # clean up our own files and stop
stale() { current || leave 0; }                    # an old run: stop without a word

say sending
gzip -c points.json > points.$RUN.gz || { say "error could not compress the drawing"; leave 1; }

# 1. Upload. Up to eight tries. A real answer from the node ("busy", "token required") is final, though,
# and so is a Wi-Fi login page.
RID="hh-$(date +%s)-$$"
id=
attempt=0
while [ -z "$id" ] && [ $attempt -lt 8 ]; do
  stale
  attempt=$((attempt + 1))
  resp=$($CURL -m 25 -X POST -H "Content-Type: application/json" -H "Content-Encoding: gzip" -H "X-Request-Id: $RID" --data-binary @points.$RUN.gz "$SERVER/api/draw")
  id=$(echo "$resp" | sed -n 's/.*"id": *"\([0-9a-f]*\)".*/\1/p')
  [ -n "$id" ] && break
  case "$resp" in *'"error"'*) break ;; esac
  case "$resp" in *'<html'*|*'<HTML'*)         # a Wi-Fi that wants a login answers with its own web page
    say "error this Wi-Fi shows a login page, so use a network without one"
    leave 1 ;;
  esac
  say "sending, try $((attempt + 1))"
  sleep 2
done
if [ -z "$id" ]; then
  say "error $(echo "${resp:-cannot reach $SERVER}" | cut -c1-80)"
  leave 1
fi

# 2. Wait. Each request is held open by the node for up to 25 seconds, so this is a handful of connections.
start=$(date +%s)
say "waiting 0"
s=
while [ $(( $(date +%s) - start )) -lt 600 ]; do
  stale
  s=$($CURL -m 35 "$SERVER/api/jobs/$id?wait=25")
  case "$s" in
    *'"status": "done"'*) break ;;
    *'"status": "error"'*)
      say "error $(echo "$s" | cut -c1-80)"
      leave 1 ;;
    '') say "waiting $(( $(date +%s) - start )) lost"; sleep 2; continue ;;   # the connection dropped: say so, ask again
  esac
  say "waiting $(( $(date +%s) - start ))"
done
case "$s" in *'"status": "done"'*) ;; *) say "error timed out"; leave 1 ;; esac

# 3. Fetch the art, gzipped, up to six tries. It lands in a file of its own and is moved to grid.txt only if this
# run is still the current one.
say fetching
attempt=0
while [ $attempt -lt 6 ]; do
  stale
  attempt=$((attempt + 1))
  if $CURL -m 25 -o grid.$RUN.gz "$SERVER/api/jobs/$id/grid.txt.gz" && gunzip -c grid.$RUN.gz > grid.$RUN.txt 2>/dev/null && [ -s grid.$RUN.txt ]; then
    stale
    mv grid.$RUN.txt grid.txt && say done
    leave 0
  fi
  rm -f grid.$RUN.txt
  sleep 2
done
say "error could not fetch the art"
leave 1
