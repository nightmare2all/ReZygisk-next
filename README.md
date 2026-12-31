> **EXPERIMENTAL — DO NOT LET YOUR PHONE INTO BOOTLOOP.**
> Unverified Pure C `feat/custom-hiding` fork (KernelSU UAPI v7 / custom hiding). Not tested on hardware or CI yet—do not flash blindly.

# ReZygisk

[Español(Argentina)](/READMEs/README_es-AR.md)|[Bahasa Indonesia](/READMEs/README_id-ID.md)|[Português Brasileiro](/READMEs/README_pt-BR.md)|[Українська](/READMEs/README_uk-UA.md)|[Tiếng Việt](/READMEs/README_vi-VN.md)|[فارسی](/READMEs/README_fa-IR.md)|[简体中文](/READMEs/README_zh-CN.md)

ReZygisk is a fork of Zygisk Next, a standalone implementation of Zygisk, providing Zygisk API support for KernelSU, APatch and Magisk.

The codebase has been rewritten to C entirely, bringing not only a much cleaner codebase that is easier to follow, but also a lighter binaries that are also faster. Custom linkers also have been introduced to future-proof ReZygisk against future detections, not using system linker at all in normal circunstances, defeating any linker-based detection.

## Why?

The latest releases of Zygisk Next are not open-source, reserving entirely the code for its developers. Not only does that limit our ability to contribute to the project, but also impossibilities the audit of the code, which is a major security concern, as Zygisk Next is a module that runs with superuser (root) privileges, having access to the entire system.

The Zygisk Next developers are famous and trusted in the Android community, however, this doesn't mean that the code is not malicious or vulnerable. We (PerformanC) understand they have their reasons to keep the code closed-source, but we believe the contrary.

## Advantages

- FOSS (Forever)

## Dependencies

| Tool            | Description                            |
|-----------------|----------------------------------------|
| `Android NDK`   | Native Development Kit for Android     |

### C Dependencies

| Dependency  | Description                   |
|-------------|-------------------------------|
| `PLTI`      | Simple PLT Hook for Android   |
| `CSOLoader` | SOTA Linux custom linker      |

## Installation

### 1. Select the right zip

The selection of the build/zip is important, as it will determine how hidden and stable ReZygisk will be. This, however, is not a hard task:

- `release` should be the one chosen for most cases, it removes app-level logging and offers more optimized binaries.
- `debug`, however, offers the opposite, with heavy logging and no optimizations, For this reason, **you should only use it for debugging purposes** and **when obtaining logs for creating an Issue**.

As for branches, you should always use the `main` branch, unless told otherwise by the developers, or if you want to test upcoming features and are aware of the risks involved.

### 2. Flash the zip

After choosing the right build, you should flash it using your current root manager, like Magisk or KernelSU. You can do this by going to the `Modules` section of your root manager and selecting the zip you downloaded.

After flashing, check the installation logs to ensure there are no errors, and if everything is fine, you can reboot your device.

> [!WARNING]
> Magisk users should disable built-in Zygisk, as it will conflict with ReZygisk. This can be done by going to the `Settings` section of Magisk and disabling the `Zygisk` option.

### 3. Verify the installation

After rebooting, you can verify if ReZygisk is working properly by checking the module description in the `Modules` section of your root manager. The description should indicate that the necessary daemons are running. For example, if your environment supports both 64-bit and 32-bit, it should look similar to this: `[Monitor: ✅, ReZygisk 64-bit: ✅, ReZygisk 32-bit: ✅] Standalone implementation of Zygisk.`

## Translation

There are currently two different ways to contribute translations for ReZygisk:

- For translations of the README, you can create a new file in the `READMEs` folder, following the naming convention of `README_<language>.md`, where `<language>` is the language code (e.g., `README_pt-BR.md` for Brazilian Portuguese), and open a pull request to the `main` branch with your changes.
- For translations of the ReZygisk WebUI, you should first contribute to our [Crowdin](https://crowdin.com/project/rezygisk). Once approved retrieve the `.json` file from there and open a pull request with your changes -- adding the `.json` file to the `webroot/lang` folder and your credits to the `TRANSLATOR.md` file, in alphabetic order.

## Support

For any question related to ReZygisk or other PerformanC projects, feel free to join any of the following channels below:

- Discord Channel: [PerformanC](https://discord.gg/uPveNfTuCJ)
- ReZygisk Telegram Channel: [@rezygisk](https://t.me/rezygisk)
- PerformanC Telegram Channel: [@performancorg](https://t.me/performancorg)
- PerformanC Signal Group: [@performanc](https://signal.group/#CjQKID3SS8N5y4lXj3VjjGxVJnzNsTIuaYZjj3i8UhipAS0gEhAedxPjT5WjbOs6FUuXptcT)

## Contribution

It is mandatory to follow PerformanC's [Contribution Guidelines](https://github.com/PerformanC/contributing) to contribute to ReZygisk. Following its Security Policy, Code of Conduct, and syntax standard.

## Custom hiding fork (experimental)

This workspace is a fork of [PerformanC/ReZygisk](https://github.com/PerformanC/ReZygisk). All original attribution, licensing, and upstream design credit belong to the PerformanC Organization. The fork adds an optional hiding engine written strictly in Pure C, without using closed-source code, binaries, or reversed snippets from other projects.

### Features

- Pure C hiding engine (`zygiskd/src/custom_hiding.c`) with a fixed 64-entry UID table, exact UID and multi-user app ID (`uid % 100000`) matching, and a fail-closed config parser.
- KernelSU UAPI compatibility layer (`zygiskd/src/ksu_uapi.c`): probes `KSU_IOCTL_GET_INFO`, uses UAPI v7 UID policy snapshot caching and change notification when available, and falls back cleanly to legacy v5/older direct queries (including SukiSU Ultra / KernelSU Next setups).
- Mount-namespace cleanup and denylist-style unmount policy reuse the existing loader hook path (`PROCESS_CUSTOM_HIDING`, `PRIVATE_MASK`, `DO_REVERT_UNMOUNT`). Root manager deny rules remain authoritative; Shamiko-style workflows and `try_umount`/SUSFS setup are not replaced.
- Opt-in crash guard (`zygiskd/src/crash_guard.c`) tracks repeated module load failures and companion crashes under `/data/adb/rezygisk/`, reports the offending module in `state.json` and the module description, and skips that module for the next boot when enabled.
- Runtime log silencing for release builds and a manual-only `bugreport.sh` helper for collecting a redacted diagnostic report.

### Build flag and config

Every custom hiding feature is compiled out by default (`ENABLE_CUSTOM_HIDING ?= 0` in `common.mk`). Build with `make all ENABLE_CUSTOM_HIDING=1` to enable the daemon-side parser and helpers. CI also compiles both `ENABLE_CUSTOM_HIDING=0` and `ENABLE_CUSTOM_HIDING=1`.

At runtime the daemon reads `/data/adb/modules/rezygisk/custom_hiding.conf` once at startup. Keep `enabled=0` or remove the file to disable immediately. Restart the module or reboot after editing. Missing or malformed files fail closed.

| Key | Default | Meaning |
|-----|---------|---------|
| `enabled` | `0` | Master switch. `0` disables every custom hiding feature. |
| `target_uids` | empty | Comma-separated UIDs or app IDs (`uid % 100000`), maximum 64 entries. |
| `hide_policy` | `none` | `none`, `mount`, `deny`, or `full`. `mount` requests clean mount-namespace cleanup; `deny` requests the denylist-style unmount policy; `full` requests both. |
| `mount_namespace_cleanup` | `0` | Explicitly request the clean mount namespace for targeted processes using the existing denylist clean-namespace path. |
| `deny_unmount` | `0` | Explicitly add targeted processes to the denylist-style unmount policy (additive; never replaces root manager deny rules). |
| `crash_guard` | `0` | Enable persistent tracking of repeated module load failures / companion crashes and skip the offending module for the next boot. State lives in `/data/adb/rezygisk/crash_guard.state`. |
| `release_silent_logs` | `0` | When `enabled=1`, suppress release daemon/injector logcat output. Debug builds still retain verbose logging. |

### Diagnostics

Run `sh /data/adb/modules/rezygisk/bugreport.sh` manually as root. It writes a timestamped report under `/data/adb/rezygisk/` containing the module version, root implementation, KernelSU UAPI status (`uapi.status`), config with `target_uids` redacted, module load status (`state.json`, `module.prop`, `crash_guard.status`), and recent redacted logcat lines. It does not run automatically.

### Disclaimer

This custom hiding fork is experimental and provided as-is. It is not affiliated with or endorsed by the upstream ReZygisk maintainers, KernelSU, SukiSU, Shamiko, or any root manager. It uses no closed-source or reversed code, does not replace root manager security policy, and does **not** guarantee 100% detection bypass. Use it at your own risk and make sure you have a way to recover from boot issues before flashing.

## License

ReZygisk is licensed under [AGPL 3.0](./LICENSE). You can read more about it on [Open Source Initiative](https://opensource.org/licenses/AGPL-3.0).
