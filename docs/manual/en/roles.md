# 10 · Roles and hierarchy

*[Deutsche Fassung](../de/roles.md)*

When several agents work on the same thing, the work needs dividing: one leads, one builds, one checks. QTmux has
projects, roles and a task book for this. This chapter shows how to set them up and how they work together.

**Contents:** [1 Why roles?](#1-why-roles) · [2 The terms](#2-the-terms-on-one-page) ·
[3 Creating a project](#3-creating-a-project) · [4 Assigning roles](#4-assigning-roles) ·
[5 Role set](#5-a-role-set-starts-everything-at-once) · [6 Role brief](#6-what-an-agent-learns-about-its-role) ·
[7 Families](#7-families-several-projects-together) · [8 Who may do what?](#8-who-may-do-what) ·
[9 Tasks](#9-the-life-of-a-task) · [10 Project settings](#10-project-settings) ·
[11 Overview](#11-the-overview) · [12 After a restart](#12-after-a-restart) ·
[13 Questions and answers](#13-questions-and-answers)

> **About the pictures and shortcuts.** The pictures show an invented environment. In them the menu bar sits inside the
> window; on macOS it is at the top of the screen. Shortcuts are given as “macOS / Windows and Linux”. The pictures and
> the steps come from QTmux on macOS.

## 1 Why roles?

**Without roles** all sessions are equal. Only you know which agent leads and which one checks, and you carry every
message between them yourself.

**With roles** each agent knows what it is there for, whom it reports to and who works alongside it. Tasks have a number,
a state and a review, and QTmux shows you in one place what is waiting for your decision.

Roles are optional. If you don't create a project, everything works as before.

## 2 The terms on one page

| Term | Meaning |
|---|---|
| **Session** | A terminal in QTmux, identified by its number (`#5`). It runs a shell or an agent. |
| **Project** | Sessions working on the same thing, usually in one Git directory. |
| **Family** | Several projects that belong together. A project belongs to one family at most. |
| **Role** | What a session is responsible for in its project or family. |
| **Task** | An entry in the task book, such as `A-1`, with a recipient, a state and verdicts. |

There are five roles. Each has its own symbol and colour, which you see in the sidebar, in the dialog and in the overview.

| Role | Symbol | Colour | Responsibility | Place |
|---|---|---|---|---|
| **Meta coordinator** | double chevron pointing up | pink | keeps the projects of a family in step and instructs their coordinators | family |
| **Coordinator** | diamond | violet | leads a project and assigns tasks | project |
| **Worker** | square | blue | carries out a task | project |
| **Reviewer** | triangle pointing down | orange | reviews the result, against a review profile if you want | project or family |
| **Tester** | triangle pointing right | teal | checks that it works | project or family |

A session with **no role** has no symbol. It can still belong to a project.

```mermaid
%%{init: {"flowchart": {"subGraphTitleMargin": {"top": 4, "bottom": 22}}}}%%
flowchart TD
    You(["You"])
    subgraph F["Family Fieldwork"]
        MC["Meta coordinator"]
        subgraph P1["Project Weather"]
            C1["Coordinator"]
            W1["Worker"]
            R1["Reviewer"]
            T1["Tester"]
        end
        subgraph P2["Project Kiosk"]
            C2["Coordinator"]
            W2["Worker"]
        end
    end
    You --> MC
    MC --> C1
    MC --> C2
    C1 --> W1
    C1 --- R1
    C1 --- T1
    C2 --> W2
```

An arrow means “instructs”. Reviewers and testers belong to the project, but the coordinator does not control them: their
judgement is meant to be independent.

This is what it looks like in the sidebar: a session without a project at the top, then the family “Fieldwork” with three
projects. In each project the coordinator comes first and the others are indented.

<img src="../images/roles/sidebar-roles-en.png" width="1120" alt="Sidebar with the family Fieldwork, three projects and sessions in all five roles">

Click the header of a project or family to collapse or expand it. The number on the right of the header counts the
sessions below it.

## 3 Creating a project

### The “Project detected” hint

When a session works in a Git directory, QTmux suggests a project. The hint appears at the top of the sidebar:

<img src="../images/roles/project-hint-en.png" width="331" alt="The hint “Project detected: Weather” above the list of sessions">

1. Click **“View …”**.
2. Check the name, short name, directories and sessions. Untick whatever doesn't belong. With the first project, a note above
   them says that [permissions are then enforced](#recording-or-enforcing).
3. Click **“Create project”**.

<img src="../images/roles/project-create-en.png" width="468" alt="The “Create project” dialog with the note “Permissions are enforced”, name, short name, directory and four ticked sessions">

The sessions now appear under the project's header. They don't have a role yet; you assign those in the next section.

If QTmux has found several projects, the dialog says so, for example “Suggestion 1 of 2 · 2 left”, and you move
between them with “‹” and “›”.

### “Later” and “Don't suggest again”

- **“Later”** removes the hint until the next time QTmux starts. The suggestion itself stays: you can always find it under
  **View › “Create project …”** and in the command palette (⌘K / Ctrl+K).
- **“Don't suggest again”** is permanent. The same dialog brings the suggestion back with “Suggest again”.
- To turn the hint off altogether, go to **Settings › “Role set”** and look for “Detecting projects”.

### If there is no hint

QTmux looks when it starts and when a session is added. A `cd` in a running shell does not trigger a hint. In that case
open **View › “Create project …”**; if a directory isn't suggested, pick it there with “Other directory …”. Your home
directory and the root of the file system can't become a project.

### Groups and projects with the same name

Groups exist independently of projects. If both have the same name, the group's header carries the word “Group” and the
project's header its short name in a box.

A window that belongs to a project or a family can't be put into a group as well. The menu entries are then disabled, with
the reason next to them. If it was already in a group before, QTmux remembers that: take it out of the project and it is
back there.

If a suggestion has the same name as an existing project, the dialog offers the checkbox “Add to the existing project …
instead of creating a new one”. When only the name matches, it is not ticked: you decide whether it really is the same
project.

### Adding a session later

- Drag the session's tile onto the project's header. The “Role and membership” dialog opens with the project already
  selected.
- Or open that dialog by right-clicking the tile and choose the project under “Belongs to”. “No project” takes a session
  out again.

## 4 Assigning roles

Right-click a session's tile and choose **“Role and membership …”**.

<img src="../images/roles/tile-menu-en.png" width="560" alt="A tile's context menu with the entry “Role and membership …”">

In the dialog, choose the place first, then the role, and click **“Apply”**.

<img src="../images/roles/role-dialog-en.png" width="468" alt="The “Role and membership” dialog: project Weather, role Coordinator">

- The box “What a … can do” describes the selected role before you commit to it.
- Whatever isn't possible at this place is greyed out, with the reason next to it.
- If there is no project yet, you can create it from this dialog and return here afterwards.

In the overview (⌘⇧H / Ctrl+Shift+H) you can also use the mouse: drag a symbol from the “Assign role” row onto a session's
card. Before you let go, the pointer shows what will happen, or why it isn't possible. Dropping it opens the dialog, and
nothing changes until you click “Apply”.

### What belongs where

- **Coordinators and workers** belong to a project.
- **The meta coordinator** belongs to a family, because it leads several projects at once. Without a family the role is
  therefore unavailable. [Section 7](#7-families-several-projects-together) shows how to create one.
- **Reviewers and testers** fit both. In a family they check all of its projects.
- A project has one coordinator at most, a family one meta coordinator at most.

### A review profile for the reviewer

A review profile is a label, for example “Security”. It belongs to the project and says what a reviewer can or may do. A
review can require it; then only reviewers who have it give the verdict. The reviewer learns its name and description from
the role brief. What to do in a particular review is written in the [check instructions](#the-check-instructions) instead.
If the profile doesn't exist yet, the dialog takes you there:

<img src="../images/roles/review-profile-en.png" width="468" alt="The role dialog with the role Reviewer selected and the “Project settings …” button next to the review profile">

1. Select “Reviewer” and click **“Project settings …”**.
2. Click **“Add review profile”**, enter a name and a description, and click **“Save”**.
3. You are back in the role dialog. Choose the profile and click **“Apply”**.

## 5 A role set starts everything at once

A role set creates the project for a directory and starts one session per role with its agent. The template contains a
coordinator, a reviewer and a tester, each with Claude Code and a model. Workers are not included: the coordinator creates
them when it needs them.

1. Choose **Agent › “Create role set …”**. The same entry is in the context menu of a tile and of a project header.
2. Check the directory, the name and the list of sessions.
3. Click **“Create role set”**.

<img src="../images/roles/role-set-en.png" width="468" alt="The “Create role set” dialog with a directory, the new project Kiosk and three sessions">

The sessions then appear under their project, each with its role:

<img src="../images/roles/role-set-done-en.png" width="1120" alt="The main window afterwards: project Kiosk with coordinator, reviewer and tester">

- **If the project already exists,** the role set only adds the missing roles. The dialog says what it skips.
- **The session you create the role set from** joins the project too, without a role and otherwise unchanged. This applies if
  it works in a directory of the project and does not belong to a project or family yet. The dialog tells you beforehand
  whether it joins, and if not, why. The project's coordinator may then read, operate and close it, like any session without a
  role in the project. If you do not want that, take it out again in the role dialog.
- **“QTmux does not find “claude” itself”** is only a hint. On macOS it often appears when QTmux was started from the Dock:
  QTmux then does not know every directory your shell knows. The session starts anyway. If the shell does not find the agent
  either, the terminal says so; session and role stay.
- **If something goes wrong,** QTmux undoes everything this role set has created so far and tells you why. You are never left
  with half a role set without knowing it: anything that could not be undone is named in the message.
- **The names:** each window is named after the project's short name and the role, “KI Coordinator” in the picture. Without a
  short name it is just the role; for a meta coordinator the name of the family comes first. If the name is taken, QTmux
  counts on: “KI Reviewer 2”. The name stays until you change it with “Rename …”, even if the session leaves the project.
  The sidebar, the overview and the dialogs for roles, projects and tasks all show the same one.

You change the template under **Settings › “Role set”**: role, agent, model and further options for each row. This applies
to the next role set; running sessions stay as they are.

<img src="../images/roles/role-set-template-en.png" width="822" alt="The settings page “Role set” with rows for coordinator, reviewer, tester and meta coordinator">

## 6 What an agent learns about its role

An agent shouldn't have to guess its role. QTmux gives it a **role brief**: its role, the project and family, its duty, its
review profile, whom it reports to and who else is involved.

The brief arrives in up to three ways:

1. **On connecting** to QTmux's MCP server.
2. **At the start of a conversation,** if the supplied hook is set up.
3. **As a message,** when you later change something that concerns the agent. QTmux combines several changes into one message
   and never types anything into the input line.

For this the agent must be connected to QTmux. To receive the message it also needs an inbox. The
[MCP documentation](../../MCP.md) (in German) explains how to set up both.

**On Windows** the second way isn't available: the hook is a shell script, and there is no version for Windows yet. QTmux
sends the brief on connecting there too, provided it can match the agent to its session; how reliably that works on Windows
has not been measured. A later message reaches it there under the same condition, and only if it keeps an inbox open with
the tool `await_message`. The direct way into a running Claude Code session works only on macOS and Linux.

An agent can look things up itself at any time: the tool `whoami` tells it its role, including the brief, and `list_team`
the others involved.

## 7 Families: several projects together

A family is worthwhile when projects depend on each other and someone should keep track of all of them.

### Creating a family

- Right-click a project's header › **“Add to a new family …”**. This entry appears as long as there is no family yet.
- Or **View › “Create family …”**, also in the command palette and in the overview.

<img src="../images/roles/project-menu-en.png" width="560" alt="A project's context menu with “Add to a new family …”">

Enter a name, tick the projects and click **“Create”**.

<img src="../images/roles/family-create-en.png" width="468" alt="The “Create family” dialog with the name Fieldwork and two ticked projects">

### Adding, moving and removing projects

**With the mouse:** in the overview, drag the project's card by its top edge into the family's frame. The pointer shows what
dropping it will do.

<img src="../images/roles/overview-drag-en.png" width="1360" alt="Overview: the project Manual is being dragged into the frame of the family Fieldwork">

**From the project's menu:** “Add to family” or “Move to another family”, and “Remove from family”. **From the family's
menu:** “Assign projects …” lists all projects for ticking.

If open tasks are affected, QTmux asks first.

### Appointing the meta coordinator

Open “Role and membership …” for the session, choose the **family** under “Belongs to”, then “Meta coordinator”.

<img src="../images/roles/meta-coordinator-en.png" width="468" alt="The role dialog: family Fieldwork, role Meta coordinator">

If you want a new session for this, choose “Create role set …” in the family's menu. It starts only the meta coordinator.

### Dissolving a family

Right-click the family's header › **“Dissolve family …”**.

<img src="../images/roles/family-menu-en.png" width="560" alt="A family's context menu with “Assign projects …”, “Rename …” and “Dissolve family …”">

QTmux first shows what will happen:

<img src="../images/roles/family-dissolve-en.png" width="488" alt="The confirmation “Dissolve family” with the projects and sessions affected">

- The projects remain, with their sessions and roles.
- No session ends. Sessions that belonged directly to the family, such as the meta coordinator, lose their place and role.
- The family's open tasks are withdrawn. If there are any, the confirmation lists them.

## 8 Who may do what?

Permissions govern what an **agent may do to other sessions through QTmux's MCP server**. Nothing changes for you in the
user interface.

| Role | sees and reads | controls | creates sessions |
|---|---|---|---|
| **Meta coordinator** | everything in the family | the coordinators of its projects | no |
| **Coordinator** | its project | workers and sessions with no role in its project | yes, in its project |
| **Worker** | itself | itself | no |
| **Reviewer, tester** in a project | the project | itself | no |
| **Reviewer, tester** in a family | everything in the family | itself | no |
| **no role** | as before | as before | as before |

“Controls” means things like entering text, sending keys or closing. Every role controls itself. Only you change projects,
families and roles; there is no MCP tool for it. QTmux assigns one role by itself: a session created by the coordinator of a
project immediately becomes a worker in that project.

### The chain of command

Messages go one level up or down, not sideways between equals.

```mermaid
flowchart TD
    You(["You"])
    MC["Meta coordinator"]
    C["Coordinator"]
    W["Worker"]
    RT["Reviewer and tester"]
    You <-->|"decisions, questions"| MC
    MC <-->|"family tasks, reports"| C
    C <-->|"tasks, reports"| W
    C <-.->|"messages only"| RT
```

If a level is missing, the next one takes over: a coordinator without a family reports directly to you. If a project has
sessions with roles but no coordinator, the overview shows that under “Waiting for you”; the same goes for a family without
a meta coordinator.

### Recording or enforcing

**Enforcing** means QTmux refuses what a session's role doesn't permit. **Recording** means it doesn't stop anyone and only
notes what would have been refused. That lets you see whether your setup fits the way your agents work before it has
consequences.

**With your first setup, QTmux turns enforcing on.** The dialog in which you create the first project, the first family or
the first role set tells you beforehand. This doesn't happen if you have ever changed the switch yourself, nor on
Windows. QTmux never switches over a setup that already existed; there it keeps recording until you turn the switch on.

<img src="../images/roles/rights-en.png" width="822" alt="The settings page “Role permissions” with “Enforce permissions” switched on">

Under **Settings › “Role permissions”** you choose:

- **“Enforce permissions”:** off means recording only. On means a call that isn't permitted is refused, and the agent is told
  why. On Windows this can't be turned on yet.
- **“Unrecognized programs”:** callers that QTmux can't match to a session, for example from the network. “As today” (the
  default) lets them do everything, “Read only” only allows reading, “Refuse” allows nothing. The choice only applies while
  permissions are enforced. If QTmux can't identify the program at all, for example because it runs under another user
  account, it refuses the call then, whichever you choose.
- **“Refused calls”:** the list of those calls. It never contains text or screen contents.

In both cases, a session created by the coordinator of a project automatically becomes a worker in that project. While QTmux
is only recording, the coordinator can do without that, for example for a plain shell that runs a build; while permissions
are enforced, it can't.

The role brief of each session also says which of the two applies. If you change it, the next answer gives the new state.

**If QTmux can't load your structure.** If the file with families, projects and roles is locked or damaged at startup, or
comes from a newer version, a red notice above the terminal gives the reason and what you can do. While permissions are
enforced, agents may then only read over MCP, because QTmux doesn't know who may do what. They can't send each other
messages or report on tasks either. During that time, no visibility limits apply to reading: an agent can also
read screens that its role otherwise hides from it. You can use everything as usual. If the file is missing altogether, QTmux starts without a structure and nothing is refused because of a role.

**What permissions don't do.** They only take effect at QTmux's MCP interface. They don't check what an agent does in its own
terminal: QTmux won't prevent a `git push`, for example. Nor does QTmux protect the files where it stores the structure and
the tasks from other programs running under your user account. And as long as “Unrecognized programs” is set to “As today”,
such callers have no limits if QTmux can identify the program. Roles organise the collaboration; they don't protect you against a malicious program.

## 9 The life of a task

The task book records who is to do what, which state was reviewed and who approved the release. Agents keep it using tools of
the MCP server; you see it in the sidebar and in the overview. The rules in this section always apply, even while
permissions are only being recorded.

**You start it off in conversation.** Tell the coordinator in its terminal what you want; it assigns the task. The user
interface has no button for that.

```mermaid
flowchart TD
    A["assigned"] --> B["in progress"]
    B -->|"report with a commit"| C["in review"]
    C -->|"a check raises an issue"| D["rework"]
    D -->|"new report"| C
    C -->|"all checks done"| E["approved"]
    E -->|"release approved"| F["cleared to ship"]
    E -->|"sent back"| D
    F -->|"sent back"| D
    F -->|"reported as shipped"| G(["shipped"])
```

The picture shows the usual way. In addition:

- **New commit:** if the worker reports one while the task is in review, approved or cleared to ship, the task goes back to
  “in review”.
- **No checks:** the completion report leads straight to “approved”.
- **What ships is changed:** a task that is cleared to ship goes back to “approved”.
- **Exception:** if you grant one for the check that raised the issue, “rework” becomes “approved” when all other checks are
  done, otherwise “in review” again. If the task was sent back, a new report has to come first.
- **Changed check chain:** if a check is added, a task that is approved or cleared to ship goes back to “in review”. If the
  check that raised the issue is removed, the same applies as for an exception.
- **Start of rework:** when the worker reports it, the task is “in progress” again.
- **Withdrawing** a task is possible from any open state.

**When the approval to release lapses:** when a new commit is reported, when what ships is changed, when a check is no
longer done after a change to the check chain, and when the task is sent back. It also lapses when QTmux starts, if it doesn't match the stored
commit. The release then has to be approved again.

### Who reports what?

| Step | Who |
|---|---|
| assign a task | the coordinator within the project, the meta coordinator to the coordinators of its family |
| report the start and completion | only the recipient. The completion report names the commit. |
| verdict | a tester or reviewer whose role and review profile match the check, once it is that check's turn, and never someone who was involved in the task |
| ask for an exception | recipient or assigner |
| grant an exception | only you |
| approve the release | you, or the next level up if the project is set that way |
| report as shipped, withdraw | the assigner or you |

### The check chain

A **check** is something a task has to pass. There are two types:

- **Test:** checks that it runs. A tester gives the verdict.
- **Review:** reads the change and raises issues. A reviewer gives the verdict; if you like, only one with a certain review
  profile.

All checks together form the project's **check chain**. You define it in the [project settings](#10-project-settings). **By
default it is empty:** a task is then approved as soon as it is reported complete.

**The order counts.** The second check only starts once the first has been passed or skipped. Until then QTmux accepts no
verdict on it, and its checkers don't hear about the task yet.

```mermaid
sequenceDiagram
    participant C as Coordinator
    participant W as Worker
    participant T as Tester
    participant R as Reviewer
    participant Y as You
    C->>W: task A-1
    W->>W: works, creates a commit
    W->>T: ready to be checked, check 1 “Test”
    T-->>W: raises an issue
    W->>W: fixes it, new commit
    W->>T: ready to be checked again
    T->>R: test passed, check 2 “Review” is next
    R->>C: review passed
    Note over Y: appears under “Waiting for you”
    Y->>C: release approved
    C->>C: ships it and reports it
```

**What the checker receives.** When it is a check's turn, QTmux asks everyone who may judge it for a verdict. The message names
the task, the check and the commit, followed by your [check instructions](#the-check-instructions) word for word. If you
haven't written any, the agent checks at its own discretion, and the message says so. One verdict is enough; if several are given, the latest counts.

A verdict applies to exactly the commit that was reported. When a new commit arrives, earlier verdicts and any approval
already given lapse, and checking starts again at the first check. An exception you have granted stays: that check is skipped
for the whole task, even after a new commit.

### The checks of a task

To see how far a task has got, look under **“Pending reviews”** in the [overview](#11-the-overview). The arrow in front of the
task expands its checks:

<img src="../images/roles/task-checks-en.png" width="291" alt="Task A-1 with its checks expanded: Test passed, with checker, time and check instructions; Review open">

- **The state:** “open”, “passed”, “flagged”, “skipped” or “waits for check …”.
- **Below it,** a verdict shows who gave it, when, and what they wrote. An open check shows who may judge it.
- **“Check instructions”** expands the text the check is based on. If you changed it after the verdict, the line reads
  **“Instructions the verdict was based on”** and shows the earlier text. You can always see what the work was checked against.

The same list appears in the dialogs where you approve a release or decide on an exception, and, with the sidebar collapsed,
next to a tile while the mouse is over it.

### An example

The project “Weather” has two checks: a test and then a review.

1. You ask the session “Lead” (coordinator) to connect the wind gauge. It assigns `A-1` to “Sensors” (worker).
2. “Sensors” reports the start and later the finished commit. Its tile now shows the ID, the state and a box for each check:

   <img src="../images/roles/tile-task-en.png" width="268" alt="The tile of the session Sensors: A-1, in review, two open checks">

3. “Test runs” (tester) raises an issue. The task goes to “rework”; “Sensors” fixes it and reports a new commit.
4. “Test runs” gives the verdict “passed”, then “Review” (reviewer) does too. The task is approved and waits for you.
5. In the overview, under “Waiting for you”, click **“Review …”**. The dialog names the reviewed commit, the verdicts and what
   is to be shipped:

   <img src="../images/roles/task-release-en.png" width="468" alt="The “Approve release” dialog with the reviewed commit and two passed verdicts">

   Tick the box and click **“Approve release”**. “Send back …” returns the task for rework, “Later” leaves it for now.
6. “Lead” merges the work and reports `A-1` as shipped. That closes the task.

“What ships” is the agent's own statement. QTmux doesn't check whether the agent then does exactly that.

### An exception to the check chain

If a check isn't possible right now, perhaps because a device is missing, the agent can ask for an exception. You decide, for
this one task; the project's check chain stays as it is.

<img src="../images/roles/task-exception-en.png" width="468" alt="The “Exception to the check chain” dialog with the reason and the buttons Later, Decline and Grant exception">

### Ending a task yourself

Next to each open task in the overview there is **“End …”**. “Report as shipped” closes it as done; this is possible once it
is cleared to ship. “Withdraw” ends it without a result. Neither can be undone.

<img src="../images/roles/task-close-en.png" width="468" alt="The “End task” dialog with “Report as shipped”, “Cancel” and “Withdraw”">

### Family tasks

What a meta coordinator assigns belongs to the family. The coordinator splits it into tasks of its own project, and those go
through that project's check chain. The family task itself has no checks. It can only be reported complete once all of its
parts have been shipped or withdrawn.

## 10 Project settings

Right-click the project's header › **“Project settings …”**, or use “Settings …” on its card in the overview.

<img src="../images/roles/project-settings-en.png" width="788" alt="The “Project settings” dialog: the path of a task on the left, the check “Test” with its instructions on the right">

**On the left is the path of a task,** from top to bottom: reported for checking, the checks, approved, release. Below it is what
applies to the whole project. **On the right** you edit what is selected on the left. **At the bottom** you can always read
whether your change affects open tasks. Nothing applies until you save.

### Adding checks

A new project checks nothing. **“Set up test and review”** creates the two usual checks. Add single ones on the left with
**“Add check”**, including several of the same type.

- **Name:** what the check is called on the task and in messages to the agents. Each name can occur only once in the chain.
- **Type:** test or review.
- **Who may do the review** (reviews only): any reviewer, or only reviewers with a certain review profile. “New review profile
  …” in this list creates one on the spot.
- **“Move up” and “Move down”** change the order; you can also drag a check on the left.
- **“Remove”** only strikes the row out. Until you save, “Undo” brings the check back with everything you entered.

<img src="../images/roles/check-review-en.png" width="788" alt="The check “Review”, which requires a reviewer with the “Security” profile">

### The check instructions

Write down what the checker should do and when the check is passed. **The text goes word for word to the agent that checks.** The
more precise the criterion, the more useful the verdict: “Passed only if no test fails” says more than “test thoroughly”.
“Insert template” fills an empty field with a starting point for you to adapt. There is room for 2000 characters.

Only you set check instructions; no agent can change them through QTmux. Changed instructions apply from the next verdict.
Verdicts already given stay valid, also when you rename or move a check. If you change who may judge it, that is, the type or the
required review profile, it counts as a new check and open tasks have to pass it again.

### Who can check today

Each check lists the sessions that may judge it: the testers or reviewers of the project and its family. **Only running sessions
count.** If there are none, the dialog warns you, because every task then stops at this check.

- **If nobody has the role,** use “Make a session a tester …” or “Make a session a reviewer …”. You choose a session without a
  role, the role dialog opens, and afterwards you are back. Your draft is kept; the role applies at once.
- **If the checker isn't running,** start it again, or give the role to a running session.
- **If you take the role away from the last checker of a check,** the role dialog says so and requires a tick.
- **Checkers in the family** only check while the project belongs to it. If the project changes family, or you dissolve the family,
  and a check would lose its last checker, that dialog requires a tick too.

Nobody checks a task they are involved in. For a single task there may therefore be fewer.

### Review profiles

<img src="../images/roles/check-profiles-en.png" width="788" alt="The “Review profiles” page with the profile “Security” and its description">

A review profile has a name and a description. The description is part of the role brief of every reviewer who has it. Below it
you see which check requires it and who has it. You set who has it in the [role dialog](#a-review-profile-for-the-reviewer).
If it is still in use, QTmux asks before removing it.

The difference in one sentence: the review profile says **who** may check, the check instructions say **what** to check.

### Session limit and release

- **Session limit:** the coordinator may run at most this many sessions in this project. Empty or 0 means no limit.
- **Release:** by default only you approve it. You can leave that to the next level up: the coordinator for its workers, the meta
  coordinator for the coordinator. **Work then goes out without you being asked.**

### Consequences before saving

If a change affects open tasks, the button reads **“View consequences …”**. It saves nothing; it shows which task changes and
how:

<img src="../images/roles/project-consequences-en.png" width="788" alt="The “Consequences before saving” page: A-1 would be approved at once, below it the checkbox “I have read the consequences”">

“Back” returns you to the draft. If a consequence is serious, “Save anyway” stays disabled until you tick “I have read the
consequences”. Serious means: something counts as approved without being checked, an issue is dropped without rework, an agent
approves releases, or a check is left without a checker.

**Closing without saving:** if you have changed something, QTmux asks “Discard changes?”, also when you click next to the dialog
or quit QTmux. A “New review profile” you have started waits at the check until you create or cancel it; until then, “Save” is
disabled. If you start another one at a different check, the dialog first takes you back there. Removing the check or turning it
into a test discards what you started.

**Changed elsewhere:** if the settings change while you are working on them, the line at the bottom says so. Saving then saves
nothing at first. The dialog shows the new state with the rest of your changes and names what it had to take out of your draft.
Any text of yours that was dropped can be copied from there. Have a look, then save again.
The dialog then stays open until you have copied or discarded the text.

## 11 The overview

**View › “Overview”** or ⌘⇧H / Ctrl+Shift+H shows all families, projects and tasks on one surface. To go back, use “‹
Terminals”, the same shortcut or Esc.

<img src="../images/roles/overview-en.png" width="1360" alt="Overview with the family Fieldwork, the project Weather, open tasks and the “Waiting for you” panel">

**In the middle** you see the structure:

- **“No project”:** sessions you can drag onto a project card.
- **“Assign role”:** symbols you drag onto a session's card.
- **The frame of a family,** with the meta coordinator at the top and its projects below.
- **The card of a project** with its check chain, release rule, sessions and open tasks.

**On the right** you see what is open:

- **“Waiting for you”:** approvals, exceptions, vacant positions and problems with the task book. These need your decision.
- **“Pending reviews”:** tasks that are missing a verdict. The arrow in front shows their
  [checks](#the-checks-of-a-task).
- **“Approvals pending with others”:** releases that a meta coordinator may approve.

In a narrow window there is a “Waiting for you” button with the count at the top instead.

**At the top** you filter by name, role or ID, change the size and collapse everything. Your terminals keep running while the
overview is open, but their keyboard shortcuts are disabled.

A session has the same name in the overview as in the sidebar, that of its window. If several sessions run in one window, the
title of the individual one follows, for example “Lead · zsh”. The number is the same everywhere.

In the dark theme:

<img src="../images/roles/overview-dark-en.png" width="1360" alt="The same overview in the dark theme">

## 12 After a restart

- Families, projects, roles and the task book are kept, and so is which headers are collapsed.
- Sessions that QTmux restores have their place and role again. Their numbers may be different.
- Notices from the task book that nobody has collected yet are delivered later.
- If a session doesn't come back, the overview shows it as “not running” and it keeps its place. It still counts, including
  towards the maximum number.
- If you close a session yourself, it no longer belongs to the project.

A [saved view](restore.md#taking-a-view-to-another-computer) takes projects and roles to another computer, but not the tasks.

## 13 Questions and answers

**How do I create a review profile?**
In the project settings with “Add review profile”. The role dialog takes you there once you have selected “Reviewer”.
[Section 4](#a-review-profile-for-the-reviewer)

**Why can't I assign a meta coordinator?**
It belongs to a family. Create one and choose it in the role dialog under “Belongs to”.
[Section 7](#appointing-the-meta-coordinator)

**I clicked “Later”. How do I get a project after all?**
With View › “Create project …”. The suggestion is still there.

**How do I put a project into a family?**
Drag its card into the family's frame in the overview, or choose “Add to family” in the project's menu.

**Why can't I put a window into a group?**
Because it belongs to a project or a family. The reason is in the menu below “Group”.
[Groups and projects](#groups-and-projects-with-the-same-name)

**Why can an agent do everything despite its role?**
Then QTmux is only recording, for example because the setup has existed for a while. Turn on “Enforce permissions”. [Section 8](#recording-or-enforcing)

**My task was approved immediately, without any check. Why?**
The project's check chain is empty. Define it in the project settings.

**Why can't my tester give a verdict?**
There are three possible reasons. An earlier check isn't done yet; then the tester's turn comes later. Or the check is a
review, which only a reviewer can judge. Or the session was itself involved in the task; then you need another session, or
you grant an exception.

**A task is stuck “in review”. Why?**
Expand it in the overview under “Pending reviews”. The first check marked “open” is the one whose turn it is; below it you see
who may judge it, or “no checker in the project”. [Section 10](#who-can-check-today)

**Does this work with every agent?**
You can give projects and roles to any session. Tasks and reports require the agent to be connected to QTmux's MCP server.
How to do that is described under [Remote control for agents (MCP)](mcp.md#connecting-an-agent).

**How do I get rid of it all again?**
Dissolve the family and delete the projects from the menu on the project header (“Delete project …”). Your sessions keep running,
without a role.

---

[Contents](README.md) · back: [Staying up to date](updates.md) · next: [When something doesn't work](troubleshooting.md)
