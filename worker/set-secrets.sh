#!/bin/sh
# Copies the claude-relay token into this Worker's RELAY_TOKEN secret.
# The token goes over a pipe, never into argv or the terminal.
set -e
cd "$(dirname "$0")"
python3 -c 'import json,os;print(json.load(open(os.path.expanduser("~/.claude/claude-meter/relay.json")))["token"],end="")' \
  | npx wrangler secret put RELAY_TOKEN
