# Progress tracking

## Which document holds what

One fact lives in one place; the others link to it.

| Document | Holds | Update |
| --- | --- | --- |
| [Handoff](../progress/ACTIVE_PASS.md) | The state now: the pass's open work, missing checks, what waits for the user | At every pass's end and before an interruption |
| [Implementation plan](IMPLEMENTATION_PLAN.md) | Decisions, and the order of work ("Next") | When an item is done, added or reordered |
| [PROG.md](../PROG.md) | What works, recent changes, known problems, numbers | After a verified change of any of them |
| `docs/progress/YYYY-MM.md` | What each pass did, found and measured | One entry a pass, appended; history is kept |
| `docs/plans/<subsystem>/` | A subsystem's current design, evidence and results | When the design or the evidence changes |
| [Versions compared](../reference/VERSION_COMPARISON.md) | Dropped and late frames and input lag, by release | At each release, and after a measured change of them |
| [Recipes](../guides/RECIPES.md) | Runs worth repeating, ids, lessons | When a run is worth repeating or a mistake should not be |
| [Tools](../guides/TOOLS.md) | Each tool and `BT2_` variable, a line or two | With the tool |
| [Runtime layout](../guides/RUNTIME_LAYOUT.md) | What each source file is for | With the file |
| `README.md` | What a player needs; no progress tracker (the user) | When a player sees the change |

**Rewrite, don't append** ([AGENTS.md](../../AGENTS.md#documentation)): only the monthly history grows. What a plan or guide no longer needs
goes to the month's entry if it is worth keeping, else away. Keep entries short: the result, its date and its scope. PROG.md carries only
the current measurements.

## Every pass

1. **Start:** read the handoff; note the goal.
2. **During:** keep missing checks in the handoff when the pass may be interrupted: files, evidence and commands to resume, never chat history.
3. **End:** the gate, then the month's entry, the plan, PROG.md, "Next" and the handoff. Clean up, check encoding and links, review the
   staged files, commit and push. Keep the last good numbers if the latest change has not run successfully. No unverified code in a
   documentation-only commit.

## Grades

In PROG.md, by evidence (the user). A part takes the strongest grade its main behavior has; weaker ones for a part of it go in the note.

- **compared:** with the original in PCSX2, or byte for byte with what it writes, for the scope its note states.
- **played:** played, watched or listened to by the user, not compared.
- **automated:** reached by automated runs only.

During a pass a change is **unverified** (name the missing checks), **verified in isolation** (a bounded test; name its scope), **verified in
startup** (the full startup run, with its comparisons, builds and tests), or **blocked** (name the boundary and what is missing). Only
verified evidence changes a grade. No completion percentages: counts of functions, calls and map entries are different things.

## Machine-readable measurements

`docs/progress/latest.json` is a numeric snapshot of a startup measurement: allowlisted counters only, no game data.

```powershell
python tools/docs/export_startup_progress.py --report work/bt2-generation/entry-stop.json --measured-on YYYY-MM-DD [--verification verified] [--check]
```

`--verification verified` only after the pass's gate. It measures a startup checkpoint, not builds, tests or completeness.
