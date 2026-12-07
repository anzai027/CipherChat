# CipherChat 协作约定

- 用最浅显、易懂的中文解释道理和概念，第一次使用缩写时说明含义。
- 变量名优先用一个自然的英文单词，必要时可以带数字。注释用简洁中文，每处最多一句。
- 主要业务逻辑使用 C++20，QML 负责界面。Rust 仅用于密码库桥接等明确划定的部分。
- 优先使用 Windows x64、MSVC、CMake 和 Ninja。调用 WSL 需要提权。读图时优先使用模型的视觉能力。
- 按 [需求](REQUIREMENTS.md) 和 [路线图](ROADMAP.md) 控制迭代范围。引用依赖接口前，查对应版本的官方文档或源码。
- 验证后记录实际环境、命令、输入和输出。分别标明完成、待验证和待实现的工作。
- 保留课程原始资料。保护私钥、凭据、真实会话数据及本机配置。安装依赖使用已确认的官方来源。

# CipherChat — Agent Development Instructions

## Project Requirements

- The primary business logic must be implemented in modern C++20.
- QML is responsible for presentation and UI interaction, not core business logic.
- Rust may be used for third-party cryptographic library integration and minimal FFI adapters.
- Use modular architecture and separate client, server, protocol, cryptography, persistence, and UI components.

## Development Workflow

- Follow the current milestone in docs/ROADMAP.md.
- Do not implement unrelated future features without approval.
- Inspect existing implementation before making changes.
- Preserve working features and avoid unnecessary architectural rewrites.
- Build the project and execute relevant tests after changes.
- Add regression tests for confirmed bugs.
- Do not fabricate test results, screenshots, benchmark results, or successful builds.
- Report failures and incomplete functionality explicitly.

## Security Requirements

- Never invent custom cryptographic algorithms or silently replace the approved security protocol.
- Never disable TLS certificate or hostname verification to make tests pass.
- Never hardcode production passwords, private keys, or encryption keys.
- Never log plaintext message contents, passwords, private keys, or cryptographic session secrets in production mode.
- Use established cryptographic libraries and secure random-number generators.
- Do not silently accept unexpected identity-key changes.
- Validate all incoming messages, lengths, types, and authorization requirements.
- Prevent replay attacks, unauthorized message access, and unbounded memory allocation.
- Keep client private keys separate from server-side data.
- Use explicit error handling and fail securely.

## Code Quality

- Prefer RAII, smart pointers, clear ownership and const-correctness.
- Use descriptive English identifiers.
- Avoid unnecessary inheritance and overengineering.
- Keep GUI, networking, business logic, and cryptography separated.
- Document security-sensitive code and important design decisions.

## Dependency Management

- Pin dependency versions or commits.
- Verify official documentation and actual APIs.
- Record dependency sources and licenses.
- Do not copy entire external applications.
- Obtain approval before adding major dependencies or changing the security architecture.

## Definition of Done

A task is complete only when:

1. The intended implementation is present.
2. The project builds successfully in the tested environment.
3. Relevant tests have actually been executed.
4. Existing features have not regressed.
5. Documentation reflects the actual implementation.
6. Remaining limitations and failures are reported.

At the end of each milestone, report modified files, actual build commands, test results, known issues, security implications, and recommended next steps.



Do not claim production-grade security or independent security auditing.

## Git Version Control and Development Workflow

### 1. General Rules

- Git version control is mandatory for all development tasks.
- The `main` branch must always contain a stable and verified version of the project.
- Never directly implement new features on the `main` branch.
- Preserve existing user changes and uncommitted work.
- Do not overwrite or discard changes made by the user or other agents.

### 2. Before Starting a Task

Before making any code changes:

1. Run `git status` to inspect the working tree.
2. Check the current branch and recent commit history.
3. Read the current milestone in `docs/ROADMAP.md`.
4. Create or reuse an appropriate development branch.

Use the following branch naming conventions:

- `feature/` — new features.
- `fix/` — bug fixes.
- `security/` — security improvements.
- `refactor/` — code refactoring.
- `test/` — testing improvements.
- `docs/` — documentation updates.
- `release/` — release preparation.

If unrelated uncommitted changes are present, do not discard them. Isolate the task safely or report the conflict.

### 3. During Development

- Divide complex tasks into small, logical and independently reviewable changes.
- Create meaningful atomic commits for completed and verified changes.
- Avoid combining unrelated modifications in a single commit.
- Do not commit broken or untested implementations as completed features.
- Keep the development branch synchronized with the approved project architecture.

### 4. After Completing a Task

Before declaring any development task complete:

1. Inspect changes using `git status`, `git diff`, and `git diff --staged`.
2. Build the project.
3. Execute relevant automated tests and regression tests.
4. Fix confirmed issues within the scope of the task.
5. Update relevant documentation.
6. Update `CHANGELOG.md` when appropriate.
7. Record actual test results in `docs/TEST_REPORT.md`.
8. Stage only files related to the current task.
9. Inspect staged changes for credentials, secrets, generated files and unrelated modifications.
10. Create a Git commit with a descriptive commit message.
11. Report the commit hash, branch name, build results and test results.
12. Verify the final working tree status.

If the build or required tests fail, report the failure explicitly. Do not merge the changes into `main` or mark the milestone as completed.

### 5. Commit Message Convention

Follow Conventional Commits:

- `feat:` — new functionality.
- `fix:` — bug fixes.
- `refactor:` — code restructuring.
- `perf:` — performance improvements.
- `test:` — automated tests.
- `docs:` — documentation.
- `build:` — build system and dependencies.
- `ci:` — continuous integration.
- `style:` — code formatting.
- `chore:` — maintenance.
- `revert:` — revert previous changes.

Examples:

- `feat(crypto): integrate libsignal FFI bridge`
- `feat(network): implement TLS message transport`
- `fix(protocol): handle fragmented TCP messages`
- `test(security): verify rejection of tampered ciphertext`
- `docs(architecture): document encryption data flow`

Commit messages must accurately describe actual changes.

### 6. Milestone Acceptance and Release Tags

When a milestone is implemented and all required tests pass:

1. Provide a milestone completion report.
2. Provide reproducible build and run instructions.
3. Wait for explicit project owner acceptance.
4. After approval, merge the development branch into `main`.
5. Run the final build and regression tests on `main`.
6. Create an annotated Git tag for the accepted milestone.

Use semantic versioning where appropriate.

Examples:

- `v0.1.0` — cryptographic proof of concept.
- `v0.2.0` — TLS networking.
- `v0.3.0` — GUI messaging.
- `v0.4.0` — end-to-end encrypted messaging.
- `v1.0.0` — final course project release.

Do not create release tags for unfinished milestones.

### 7. Remote Repository Rules

- Do not push commits or tags to remote repositories without explicit authorization or an established project owner policy.
- Never force-push to shared branches.
- Never publish private data or credentials.
- Do not change repository visibility without approval.
- Do not delete remote branches or tags without approval.

### 8. Prohibited Destructive Operations

Do not execute destructive Git operations without explicit approval, including:

- `git reset --hard`
- `git clean -fd`
- `git push --force`
- Force-deleting branches.
- Rewriting published commit history.
- Discarding user modifications.

Prefer non-destructive recovery methods such as `git revert`.

### 9. Sensitive Files

Never commit:

- Private cryptographic keys.
- TLS private keys or CA signing keys.
- Passwords and access tokens.
- `.env` files containing secrets.
- User databases containing real private data.
- Plaintext chat histories.
- Cryptographic session secrets.
- IDE caches and build artifacts.
- Third-party dependency caches.

Provide reproducible scripts to generate test certificates and test keys instead of committing private key material.

### 10. Final Task Report

At the end of every task, report:

- Current branch.
- Commit hash.
- Commit message.
- Modified files.
- Build status.
- Automated test results.
- Working tree status.
- Remaining issues.
- Whether the changes are ready for owner review.
- Whether merging or tagging requires approval.

Git commits are not a substitute for actual testing. Never fabricate successful builds, test results or completed functionality.
