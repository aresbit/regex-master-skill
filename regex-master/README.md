# regex-master skill

Master-level regular expression skill focused on construction, explanation, and implementation.

## Includes

- `SKILL.md`: Triggering description and execution workflow.
- `references/`: Russ Cox regex corpus map and implementation playbook.
- `scripts/regex_vm_c.c`: C regex parser/compiler/Thompson VM seed.
- `scripts/regex_vm_ocaml.ml`: OCaml regex parser/compiler/VM seed.

## Scope

- Core regular syntax: `()|*+?`, literals, escapes.
- Engine models: VM/NFA/DFA discussion and implementation guidance.
- Search-at-scale architecture: trigram prefilter + exact regex verification.

## Quick start

```bash
# C
gcc -O2 -std=c11 scripts/regex_vm_c.c -o /tmp/regex_vm_c
/tmp/regex_vm_c 'a(b|c)*d' 'abcbcd'

# OCaml
ocamlopt -O3 scripts/regex_vm_ocaml.ml -o /tmp/regex_vm_ocaml
/tmp/regex_vm_ocaml 'a(b|c)*d' 'abcbcd'
```
