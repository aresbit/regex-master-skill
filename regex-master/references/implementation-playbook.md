# Regex Engine Implementation Playbook

## 1. Scope contract

Decide and document syntax class before writing code:

- Tier A (core regular): `()|*+?` and literals.
- Tier B (safe Perl-like sugar): character classes, escapes, non-greedy quantifiers.
- Tier C (non-regular extensions): backreferences and advanced lookaround. Reject by default.

## 2. Pipeline architecture

- Parse pattern -> AST.
- AST -> bytecode / epsilon-NFA instructions.
- Execute with Thompson VM for safety baseline.
- Optional: build lazy DFA cache for fast full-match and search paths.
- Optional: add submatch tracking with Pike VM thread payload.

## 3. Instruction set (baseline)

- `CHAR c`: consume one exact byte/char then jump.
- `ANY`: consume any non-EOS char then jump.
- `SPLIT x y`: epsilon branch to `x` and `y`.
- `JMP x`: epsilon jump.
- `MATCH`: accept.
- `SAVE i`: capture boundary slot `i` (needed for group captures).

## 4. Matching modes

Support and test separately:

- Full match (`^...$` semantics over whole input).
- Partial/search match (find first location).
- Submatch extraction (group offsets).

## 5. Performance doctrine

- Enforce linear-time VM progression over input.
- Deduplicate active threads by program counter and priority rule.
- Bound DFA cache memory; permit cache reset fallback.
- Use literal-prefix and trigram prefilters for large-corpus search.

## 6. Correctness doctrine

- Golden tests: parser AST snapshots, compiled bytecode snapshots, match results.
- Cross-check engine outputs against RE2 where features overlap.
- Include edge tests: empty regex, empty input, nested quantifiers, ambiguous alternation.
- Include adversarial patterns like `(a?){n}a{n}` style families to validate non-backtracking behavior.

## 7. Language implementation guidance

### C

- Use compact arrays for instruction memory and thread lists.
- Avoid recursion in matching loop for robustness.
- Keep parser recursion depth bounded or iterative for hostile inputs.

### OCaml

- Use algebraic data types for AST and instructions.
- Keep compile step pure where possible; isolate mutable buffers in backend.
- Expose deterministic module interfaces: `parse`, `compile`, `full_match`, `search`.

## 8. Code search integration checklist

- Generate trigram query approximation from regex.
- Evaluate trigram boolean expression against inverted index.
- Run full regex VM only on candidate files.
- Track and report filter selectivity to tune query simplification heuristics.
