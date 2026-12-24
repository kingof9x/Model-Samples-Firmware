# Review fixes for open PRs (2026-12-24)

Each folder holds the fix commits for one PR, made on top of that PR's branch head. Apply with:

```
git checkout <pr-branch>
git am --3way fixes/prN/*.patch
```

- pr2 (branch `claude/project-thread-mhtw58`): Stop tracking Python bytecode caches
- pr5 (branch `claude/project-thread-gkmgkw`): Chop engine: guard empty and very short samples, cap Live Fill shift
- pr6 (branch `claude/project-thread-uqqwcu`): stretch: keep the sequencer position inside one Len; stretch: fix two out-of-bounds reads and a hang in CLEAN; stretch: random-settings test under the sanitizers (make fuzz, in CI)
