# Bundled Macusanite

`macusanite/` is a portable copy of the Macusanite CLI and MCP server, v0.1.19 (tag `v0.1.19`, commit `69e54c4`) from https://github.com/h3rb/Macusanite, BSD 2-Clause. It holds only `cli/`, `src/lib/`, the manual, and `package.json`. It has no npm dependencies and needs only Node.

Run it against this vault with `macusanite.cmd` (Windows) or `macusanite.sh`, e.g. `macusanite.cmd vault doctor`.

MCP over stdio: `node 2nd/.tools/macusanite/cli/macusanite.mjs mcp stdio --vault 2nd`.

To update, replace `macusanite/` with the same folders from a newer tag and change the version above. The desktop window is not bundled; install it from the project's GitHub releases.
