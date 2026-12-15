# Agent Instructions

## Project orientation

This project implements an io-homecontrol RF diagnostic toolkit and eventually a functional blind controller using an ESP32-C3 SuperMini and CC1101 transceiver.

Read `PROJECT_SPEC.md` for the complete project requirements.

## Before starting work

- Read `docs/STATUS.md` to understand the current project state.
- Read `docs/DEVELOPMENT_PLAN.md` to identify the current milestone.
- Consult relevant documentation before making implementation decisions.
- Review existing code, tests and Git history.
- Do not repeat research or experiments that have already been documented unless verification is necessary.

## Task and branch workflow

- Start implementation only once the task is listed in `TODO.md`. Add newly authorized tasks there before starting.
- Create a dedicated feature branch from `develop` for each task. Keep an existing feature checkout dedicated to its current task and start new tasks in a separate worktree.
- Use a separate worktree by default. Reuse a clean `develop` checkout only with a specific, documented reason. Do not stash an active feature to switch tasks.
- Track active tasks under **In progress** in `TODO.md` on `develop` and record the feature branch name. Find the branch’s local checkout with `git worktree list`.
- Preserve a TODO item's wording and recorded branch name when moving it between states. If the wording or scope needs to change, prefer appending the clarification or scope change to the existing item. Rewrite the item when necessary.
- After feature verification, check out a clean `develop` and merge the feature branch into it with `git merge --no-ff <feature-branch>`. Resolve any integration conflicts in the `develop` checkout so the previous `develop` commit is the merge commit's first parent. If the `develop` checkout has local changes, leave the feature ready to merge and keep its worktree. After merging, move the TODO item to **Completed**, remove the feature worktree, and finish on the merged `develop`.
- Use Git's standard merge subject with both branch names: `Merge branch '<source>' into <target>`. Keep this subject when resolving merge conflicts. Add any explanation in the commit body.
- When moving a task to **Completed**, choose a group based on the task’s main deliverable. If a suitable group exists, add the task as its first item so the group stays newest first. Otherwise, add the task at the top of **Completed**, with a new group heading if needed.

## Prompt classification
User prompts may contain the following prefixes:

TLDR:
Q: "How does this work?" - Explain.
T: "Do this." - Execute.
P: "Would this approach work? - Evaluate a specific idea.
D: "What should we do?" - Explore options.

### Q: Question
- Answer directly.
- Add the question and response to a Q&A document if explicitly requested by the user or if you think the question and answer are of high value to keep as part of the repository.
- Do not add every question and answer to the Q&A document to not pollute the repo.

### T: Task
- Implement the requested task.
- Follow the established implementation workflow.
- If implementation is deffered add it to TODO.md.

### P: Proposal
- Investigate feasibility.
- Evaluate complexity, risks, and architectural impact.
- Explain trade offs and provide recommendation.
- If clearly feasible, beneficial and low risk add it to TODO.md,
- otherwise request user approval or discussion before proceeding.
- Never implement a proposal without explicit approval.

### D: Design
- Analyze the existing implementation and requirements.
- Identify possible design approaches.
- Compare alternatives.
- Recommend the most suitable approach.
- Identify potential risks and trade-offs.
- Do not modify code or add tasks to TODO.md unless explicitly requested.
- Ask clarifying questions when neccessary.

### General rules
- Prompts may contain multiple Q, T, P and D items.
- If a prompt has no prefix infer intent from context.
- Ask for clarification when intent is ambigous.

## Knowledge preservation

The repository is the persistent source of project knowledge. Do not rely on conversation history or agent memory.

During development, continuously document:

- Newly discovered technical information.
- Relevant external resources and source-code references.
- Verified protocol details.
- Hardware configuration and measurements.
- Engineering decisions and their rationale.
- Successful and unsuccessful experiments.
- Failed implementation approaches and why they failed.
- Known limitations and unresolved questions.

Store information in the appropriate documentation file rather than creating duplicate or scattered notes.

## Research discipline

For technical findings, distinguish between:

- Manufacturer-documented information.
- Information derived from open-source implementations.
- Experimentally verified information.
- Unverified hypotheses.

Include source URLs, repository commit hashes, source file paths and relevant function names wherever practical.

Do not silently resolve contradictory information. Document the contradiction and investigate it.

## Experimental discipline

Preserve original RF captures and measurement data.

Record sufficient information to reproduce experiments, including hardware configuration, firmware version, radio settings, test conditions and observed results.

Do not claim hardware functionality has been verified unless it has actually been tested.

## Development discipline

- Prefer proven existing implementations over unnecessary reinvention.
- Keep hardware-dependent and hardware-independent functionality separated.
- Maintain automated tests for protocol parsing and other deterministic logic.
- Keep the initial diagnostic firmware receive-only.
- Do not enable active transmission or pairing without explicit authorization.
- Preserve upstream licenses and attribution.

## Before completing a development session

- Update affected documentation.
- Update `docs/STATUS.md`.
- Record newly discovered issues and unresolved questions.
- Record relevant decisions and experimental findings.
- Run applicable builds and tests.
- Clearly document what was verified and what remains untested.
- Identify the next concrete development steps.
- Leave the repository in a coherent state.

Maintain the root README.md as the public entry point to the project. Keep its description, supported functionality, repository structure, documentation links and getting-started instructions synchronized with the actual implementation. Avoid duplicating detailed technical information already maintained in other documentation files.

A future agent with no access to the current conversation must be able to continue development using only the repository.
