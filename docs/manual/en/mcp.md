# 8 · Remote control for agents (MCP)

## What for

QTmux has a built-in MCP server. MCP (Model Context Protocol) is the interface through which AI agents use
tools. With it, an agent can operate QTmux as you do: open sessions, send text, read screens, split windows
and write messages to other agents.

```mermaid
flowchart LR
  You["You"] --> C["Controlling agent"]
  C -->|MCP| Q["QTmux"]
  Q --> A["Agent A"]
  Q --> B["Agent B"]
  A -.->|done, question| Q
  B -.->|done, question| Q
  Q -.-> C
```

This is how a controlling agent hands out tasks to others and learns when they are done.

## On and off

The server is on by default and can only be reached by programs on your computer. The status bar shows
“MCP :7345”. Click it to stop or start the server, or use **Agent › Stop MCP server** (⇧⌘A / Ctrl+Shift+A)
or the switch **MCP server active** under **Settings › Agents & MCP**.

Your choice also applies after the next start. While the server is off, the sessions cannot communicate with
each other: no messages, no tasks, no “done” over MCP.

## Connecting an agent

Add an MCP server with the address `http://127.0.0.1:7345/mcp` to your agent. For Claude Code:

```sh
claude mcp add --transport http qtmux http://127.0.0.1:7345/mcp
```

When an agent connects from a QTmux session, its tile gets a red stripe. That is how you see who controls
QTmux. **Remove Controller Marker** in the menu of the tile removes the stripe.

## What an agent can't do

- read the Secrets Vault,
- change the access settings of the server,
- send text to a session in which you have just typed something. It can only override that explicitly,
- quit QTmux by closing the last window.

It can do everything else. Whoever may write text into a terminal can run commands there. Only connect
agents you trust with that. What individual agents may do can be limited with [roles](roles.md), once you
[enforce permissions](roles.md#recording-or-enforcing). A program that QTmux can't match to a session is not
affected as long as “Unrecognized programs” is set to “As today” there and QTmux
can identify the program. Enforcing permissions isn't possible
on Windows yet.

## Making it reachable over the network

![Settings of the MCP server](../images/mcp/settings-en.png)

**Settings › Agents & MCP › Reachable over the network** opens the server to other computers. QTmux then
generates an **access token** that every client has to send, also on your own computer:

```
Authorization: Bearer <token>
```

Without a token, the server doesn't start in this setting. The status bar shows “MCP LAN :7345” in yellow.
**Bind address** limits access to one network interface.

> The connection is not encrypted. Only use it in a network you trust, or through an SSH tunnel. For macOS,
> the repository includes a [firewall rule](../../../tools/pf/README.md) (in German).

## More

All tools with examples: [MCP reference](../../MCP.md) (in German). It also describes how an agent waits for
events without asking all the time.

---

[Contents](README.md) · back: [Settings](settings.md) · next: [Staying up to date](updates.md)
