# How long a lot of output takes, and what the app uses when nothing happens.
source "$root/tests/lib.sh"
python3 -c "
import random; random.seed(1)
words = 'the quick brown fox jumps over lazy dogs and terminals print many lines of plain text'.split()
print('\n'.join(' '.join(random.choice(words) for _ in range(14)) for _ in range(400000)))" > "$OT_TEMP/plain" &
python3 -c "
import random; random.seed(2)
print('\n'.join(''.join(f'\x1b[38;5;{random.randrange(256)}m{random.choice(\"abcdefgh你é\")*4}\x1b[0m ' for _ in range(16)) for _ in range(60000)))" > "$OT_TEMP/colours" &
wait %2 %3
start
used() { awk '{ print ($14 + $15) * 10 }' /proc/$app/stat; }
for it in plain colours; do
  rm -f "$OT_TEMP/time"
  type_in "s=\$(date +%s%N); cat $OT_TEMP/$it; echo \$(( (\$(date +%s%N) - s) / 1000000 )) > $OT_TEMP/time"
  for _ in $(seq 400); do [ -s "$OT_TEMP/time" ] && break; sleep 0.05; done
  echo "$it: $(($(stat -c %s "$OT_TEMP/$it") / 1000000)) MB in $(cat "$OT_TEMP/time") ms"
done
sleep 0.5; before=$(used); sleep 3; echo "idle: $(($(used) - before)) ms of processor time in 3 s"
echo "memory: $(awk '/VmRSS/ { print int($2 / 1000) }' /proc/$app/status) MB"
alive
