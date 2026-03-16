# Russ Cox Regex Canon Map

## Primary corpus

- https://swtch.com/~rsc/regexp/
- https://swtch.com/~rsc/regexp/regexp1.html
- https://swtch.com/~rsc/regexp/regexp2.html
- https://swtch.com/~rsc/regexp/regexp3.html
- https://swtch.com/~rsc/regexp/regexp4.html

## Core philosophy

- Treat regular expression implementation as automata engineering, not ad-hoc recursive backtracking.
- Separate "regular" features from non-regular features (notably backreferences, arbitrary lookaround).
- Guarantee worst-case behavior for regular subsets: linear in input size (up to regex/program-size factors), predictable memory through bounded caches.
- Prefer explicit tradeoffs over magical completeness: reject or fence features that destroy safety guarantees.

## Article-by-article extraction

### regexp1: Simple and Fast

- Show catastrophic backtracking versus Thompson NFA simulation.
- Build one state per token/operator (excluding parentheses) and simulate state sets in lock-step.
- Keep epsilon-closure and deduplicate active states to avoid exponential path explosion.
- Practical target: no pathological regular expression for supported syntax.

### regexp2: Virtual Machine Approach

- Model regex as bytecode (`char`, `split`, `jmp`, `match`, and capture ops like `save`).
- Track threads over instruction pointers; dedupe by program counter for Thompson VM.
- Add capture tracking by storing saved positions in thread state (Pike VM style).
- Encode greediness by branch priority in `split`.

### regexp3: In the Wild (RE2)

- Use multiple engines selected by query shape: DFA, one-pass NFA, bit-state, full NFA.
- Distinguish match questions: full match, partial match, location, submatches.
- Compile-time analysis enables fast-paths (one-pass detection, literal prefixes, etc.).
- Bound memory (for example DFA cache flush/rebuild) instead of unbounded growth.
- Deliberately exclude constructs that break guarantees (backreferences/lookaround families).

### regexp4: Trigram Index and Code Search

- For large corpora, regex engine speed alone is insufficient.
- Convert regex constraints into trigram boolean queries to prefilter candidate files.
- Search pipeline: index -> boolean trigram retrieval -> exact regex verification.
- Use precision/memory heuristics when regex-derived trigram sets become too large.

## Linked implementations worth loading on demand

- RE2: https://github.com/google/re2/
- RE1 (VM-focused): https://github.com/rsc/re1/
- Code Search trigram engine: https://github.com/google/codesearch/
- Supporting programs from article 1 (NFA/DFA scripts are linked from index page): https://swtch.com/~rsc/regexp/

## Minimal design doctrine for this skill

- Implement regular core first: concatenation, alternation, `* + ?`, grouping, character literals.
- Keep parser, IR, VM, and optional DFA as separate modules with explicit interfaces.
- Make language semantics explicit: leftmost-first (Perl-like) vs leftmost-longest (POSIX-like).
- Add unsupported-feature diagnostics early in parse stage.
- Add benchmark fixtures that include known catastrophic backtracking patterns to prove linear behavior of non-backtracking engines.
