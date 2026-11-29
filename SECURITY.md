# Security policy

- Report vulnerabilities privately to the repository owner through GitHub's private vulnerability reporting (Security tab). Do not open a
  public issue for security problems.
- Scope: the launcher (ISO parsing, file handling, process launch), the build pipeline (it executes generators locally) and the engine's
  file I/O (ISO reads, memory card writes).
- The launcher and the engine make no network connections. The build pipeline performs no downloads.
- Released binaries are not code-signed. Verify downloads against the published `SHA256SUMS.txt`.
