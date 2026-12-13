# Progress tracking

## Where each kind of information belongs

| File | Purpose | Update timing |
| --- | --- | --- |
| `docs/PROG.md` | Where things stand: what works, current work, recent changes, known problems, numbers | After a measured checkpoint or status change |
| `docs/progress/ACTIVE_PASS.md` | The handoff: the last pass, what waits for the user, how to run things | Start of a pass, meaningful transitions and interruptions |
| `docs/progress/YYYY-MM.md` | Completed pass records, previous checkpoints and detailed evidence | Append after verification; preserve history |
| Subsystem plans | Design, evidence requirements and bounded implementation steps | When the plan or evidence changes |

`PROG.md` is the source of truth for current verified progress. Keep it concise; move completed detail into the
monthly log. The handoff describes the current state for the next pass and is rewritten, not appended to; preserve
a pass's outcome in the monthly log first. README links and other references are relative Markdown links for GitHub.

## PROG.md

Written for a reader who wants the state in a minute (rewritten 2026-12-14, the user's decision; the generated status
map and `tools/docs/render_status.py` were removed then): one line on where things stand, what works and how it was
checked, what is being worked on, recent changes as one line each, known problems, numbers with their date and setup,
and how the port stands in for each PS2 part. Detail goes to the plans and the monthly log; replace stale entries
rather than adding beside them. No weighted completion estimate is used.

## Grades and verification

**Grades in PROG.md (2026-11-16, the user's decision; written as words since 2026-12-14): by evidence.**

- **compared:** with the original in PCSX2 (or byte for byte with what it writes), for the scope its note states.
- **played:** played, watched or listened to by the user (on several PCs), not compared with the original.
- **automated:** reached by automated runs only; nobody has played it.
- Work not done is named as such (incomplete, blocking, not reached).

A part takes the strongest grade its main behaviour has; a weaker grade for a part of it goes in the note.

**States of a change during a pass:**

- **Implemented, unverified:** local changes exist; required checks remain. List the exact missing checks in the handoff.
- **Verified in isolation:** a bounded test passed. Record its scope; this does not establish full startup coverage.
- **Verified in startup:** the full native startup probe executed the behavior, with the applicable capture comparison
  and build/tests passing.
- **Blocked:** identify the actual boundary and missing evidence, access or design requirement.

Only verified evidence changes a grade. Include measurement date, test scope, report location and the measured
boundary. Pending changes may be named beside the checkpoint but carry an explicit unverified label. Counts of unique
entries, call events, provisional map entries and fully restored gameplay functions are different metrics; do not
infer a completion percentage from function counts.

## Every pass, including an interrupted pass

1. Read `PROG.md` and the handoff. Record the pass goal and starting checkpoint.
2. Follow the "continue" rule in AGENTS.md: work through the implementation plan's next steps. Update pending changes
   and remaining checks as work progresses.
3. Before an interruption, record enough file paths, evidence and commands to resume. Do not rely on chat history or
   transient terminal session IDs. A question during implementation does not close the pass.
4. Run the required checks; record what passed and what remains. Keep last-known-good numbers if the latest changes
   have not been run successfully.
5. After verification, refresh `PROG.md`, append the monthly outcome and rewrite the handoff. Record the source
   commit or report used to measure results.
6. Clean pass-generated residue as AGENTS.md describes.
7. Review encoding, links and staged files, then commit and push. Do not include unverified implementation in a
   documentation-only commit.

## The README

The root `README.md` is written for players: what the port gives, requirements, install, controls, where things are,
help, how it works, credits. It carries no progress tracker (the user's decision, 2026-12-08); progress and
measurements stay in `PROG.md`. Update the README when something a player sees changes (a release, a feature,
requirements, a known problem).

## Machine-readable measurements

`progress/latest.json` is a sanitized numeric snapshot of a startup measurement, with date, scope, code verification
state, boundary and SHA-256 of the private source report. It contains no RAM, function-address lists, asset data or raw
report strings; the full probe report stays ignored. The hash identifies the measured report; it does not mean the
implementation is committed or fully verified. After an actual startup measurement, publish only its allowlisted
counters:

```powershell
python tools/docs/export_startup_progress.py --report work/bt2-generation/entry-stop.json --measured-on YYYY-MM-DD
python tools/docs/export_startup_progress.py --report work/bt2-generation/entry-stop.json --measured-on YYYY-MM-DD --check
```

Pass `--verification verified` only when the pass has passed its required gates. The exporter measures a startup
checkpoint; it does not certify build/tests, infer subsystem completion, or run the game.

Reference: [Chronicle's progress workflow](https://github.com/TheMoonPeople/Chronicle/blob/master/.github/workflows/progress.yml)
publishes generated per-region objdiff reports; its [report generator](https://github.com/TheMoonPeople/Chronicle/blob/master/scripts/build/progress_report.py)
separates executable/overlay categories. Their decompilation matching percentages do not measure BT2 runtime
completeness. No reference implementation was copied.
