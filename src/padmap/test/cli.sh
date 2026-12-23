#!/bin/bash
# The profile commands, in a throw-away configuration folder.
set -u
P=$1; export ZRN_PADMAP_DATA=$2
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export XDG_CONFIG_HOME=$T/config XDG_RUNTIME_DIR=$T; unset ZRN_PADMAP
n=0 bad=0
ok() { n=$((n+1)); if ! eval "$2"; then bad=$((bad+1)); echo "FAILED: $1"; fi; }
keys() { "$P" show "$1" | python3 -c 'import json,sys
d={a["action"]:",".join(a["keys"]) for a in json.load(sys.stdin)["actions"]}
print(" ".join(d.get(x,"-") or "none" for x in sys.argv[1:]))' "${@:2}"; }

ok "all answers are JSON" '{ $P profiles; $P actions; $P show racing; $P show nfs-mw ps2; } | python3 -c "import json,sys; [json.loads(l) for l in sys.stdin]"'
ok "defaults" '[ "$(keys nfs-mw throttle brake steer_left steer_right nitrous handbrake gear_up gear_down)" = "W S A D LEFTSHIFT SPACE UP DOWN" ]'
ok "set" '$P set racing nitrous n >/dev/null && [ "$(keys racing nitrous)" = N ]'
ok "a taken key moves" '$P set racing handbrake KEY_W | grep -q "\"throttle\"" && [ "$(keys racing handbrake throttle)" = "W none" ]'
ok "two keys" '$P set racing throttle UP,KP8 >/dev/null && [ "$(keys racing throttle menu_up)" = "UP,KP8 none" ]'
ok "reserved keys refused" '! $P set racing nitrous LEFTMETA >/dev/null 2>&1 && ! $P set racing nitrous VOLUMEUP >/dev/null 2>&1'
ok "a refusal is told on stdout" '$P set racing nitrous BOGUS 2>/dev/null | grep -q "cannot be used"'
ok "unknown action and profile" '! $P set racing fly W >/dev/null 2>&1 && ! $P show ../racing >/dev/null 2>&1 && ! $P set nope throttle W >/dev/null 2>&1'
ok "copy" '$P copy racing "My Carbon!" | grep -q my-carbon && [ "$(keys my-carbon handbrake)" = W ]'
ok "no second copy" '! $P copy racing my-carbon >/dev/null 2>&1'
ok "reset of a copy" '$P set my-carbon nitrous B >/dev/null; $P reset my-carbon; [ "$(keys my-carbon nitrous)" = N ]'
ok "reset" '$P reset racing && [ "$(keys racing nitrous handbrake throttle)" = "LEFTSHIFT SPACE W" ]'
ok "steering" '$P set racing steering.attack_ms 120 >/dev/null && $P show racing | grep -q "\"attack_ms\":120"'
ok "bad steering" '! $P set racing steering.attack_ms -5 >/dev/null 2>&1; ! $P set racing steering.x 5 >/dev/null 2>&1'
ok "pad control" '$P set racing pad.ps2.nitrous rb >/dev/null && $P show racing ps2 | grep -q "\"action\":\"nitrous\"[^}]*\"pad\":\"rb\"" && $P show racing | grep -q "\"action\":\"nitrous\"[^}]*\"pad\":\"b\""'
ok "match and assign" '[ "$(printf "a\twindows\t\tNFS Most Wanted\nb\tps2\t\tTekken 5\n" | $P match | tr "\n" " ")" = "nfs-mw gamepad " ] && $P assign b my-carbon && [ "$(printf "b\tps2\t\tTekken 5\n" | $P match)" = my-carbon ]'
ok "delete, and its game falls back" '$P delete my-carbon && [ "$(printf "b\tps2\t\tTekken 5\n" | $P match)" = gamepad ] && ! $P delete racing >/dev/null 2>&1'
ok "assign default" '$P assign b default && [ "$(printf "b\tps2\t\tNFS\n" | $P match)" = racing ]'
ok "bad game id" '! $P assign "a
[x]" racing >/dev/null 2>&1'
ok "pause without a game" '$P pause | grep -q "\"active\":false" && $P resume >/dev/null'
ok "profile none just runs the game" '$P run none -- sh -c "exit 7"; [ $? = 7 ]'
ok "a damaged file does no harm" 'printf "[keys\nthrottle\n=\nnitrous = \x01\xff\n[keys]\nbrake = X\n" > $T/config/zrn-xmb/padmap/racing.ini; [ "$(keys racing brake throttle 2>/dev/null)" = "X W" ]'
ok "no left-over files" '[ -z "$(find $T/config -name "*.ini.*")" ]'
echo "$n checks, $bad failed"; [ $bad = 0 ]
