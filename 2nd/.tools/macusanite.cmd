@echo off
rem Run the vault's bundled Macusanite CLI against this vault.
rem Needs Node 20+ on PATH, or set MACUSANITE_NODE to node.exe.
setlocal
set "HERE=%~dp0"
if not defined MACUSANITE_NODE set "MACUSANITE_NODE=node"
"%MACUSANITE_NODE%" "%HERE%macusanite\cli\macusanite.mjs" --vault "%HERE%.." %*
