# Contribute to WriterOS

Reports from writers and tests on older computers are welcome. Open an issue with the WriterOS version from **Help → About WriterOS**, the computer model, whether it booted from USB or an internal drive, steps to reproduce, and what you expected. Use a generated sample book and remove private information from evidence. Report suspected credential exposure privately through the repository’s security reporting channel if available.

For code or documentation changes:

1. Check the [roadmap](ROADMAP.md) and open an issue before starting a change to boot, storage, compatibility, or the writing workflow.
2. Build and test from a clean working tree on Linux or WSL2. Keep patches focused and add a targeted regression check when existing coverage misses the behaviour.
3. Run `sh scripts/test-host.sh` for core changes, and test boot, input, saving, and shutdown in offline QEMU for image changes. List any hardware tests you performed separately.
4. Submit a pull request with the reasoning, commands run, and results. Include the applicable third-party notice for new assets or dependencies.

Keep build output, disk images, dependency caches, and personal files out of commits. Leave physical drive tests to the reviewer or hardware owner. [Local development and GitHub workflow](docs/developing.md) · [Build guide](docs/building.md) · [Test plan](TEST_PLAN.md) · [Licence](LICENSE)
