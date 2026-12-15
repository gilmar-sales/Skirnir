# Skirnir — Agent Guidelines

## Code style

### Comments

- Write a comment only when it is strictly necessary to explain **why** the
  code is written this way: a non-obvious constraint, an ordering or locking
  requirement, a workaround for an external behavior, or a contract a caller
  cannot infer from the signature.
- Never write a comment that says **what** the code does. Express that with
  names and structure instead.
- Do not add section banners, restated signatures, or closing markers such as
  `} // namespace`.
- When you touch code that carries a comment that does not meet this bar,
  remove it.
- Public API documentation (`@brief`, `@param`, `@return`) is kept for types
  and functions that consumers call. Keep it short and state the contract.

### Naming

- The code must be self-documenting. Choose names that make the purpose clear
  at the call site, so that a reader does not need a comment to follow it.
- Prefer full, specific words over abbreviations. Name a variable for what it
  holds (`removedDefinitions`, not `defs`), and a function for what it does
  (`ExtractCachedIf`, not `Process`).
- Follow the existing conventions: `PascalCase` for types and functions,
  `camelCase` for locals and parameters, `m` prefix for members, and
  `k` prefix for constants.
- A name that needs a comment to be understood is a signal to rename it.
