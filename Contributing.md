Bug reports, hardware test results, documentation fixes and code are all welcome. The short version is in [CONTRIBUTING.md](https://github.com/bve/OpenOSC/blob/main/CONTRIBUTING.md); this page adds the background.

## Ways to help

| You can | How |
| --- | --- |
| Test on your device | Answer in [Discussions](https://github.com/bve/OpenOSC/discussions); ZT706S reports are especially valuable |
| Report a bug | [Bug report](https://github.com/bve/OpenOSC/issues/new/choose), see [[Troubleshooting]] for what to include |
| Suggest a feature | [Feature request](https://github.com/bve/OpenOSC/issues/new/choose) |
| Build an optional feature | See [[Writing a Plugin]] for DMM conversions, single-channel Scope analysis and waveform tables. Share the source, the required API version and a test input. |
| Improve this wiki | Suggest changes in Discussions |
| Write code | Pull request, see below |

## Pull requests

1. Find or open an issue in `bve/OpenOSC` for every new pull request to `main`. In the PR description, write `Fixes #123` to close the issue on merge or `Refs #123` to keep it open. Use your issue number. The [required issue check](https://github.com/bve/OpenOSC/blob/main/CONTRIBUTING.md#required-issue-reference) ignores examples in code blocks or comments.
2. Keep each pull request focused on one change and complete the contribution agreement in the template.
3. `pio run` must build **all four** environments **without new warnings** ([[Building]]).
4. Test on hardware when behavior changes, and say which model you used. If you could not test, say so.
5. Never add code that writes to the protected boot block `0x08000000`–`0x0801FFFF` ([[Memory and Flash Layout]]).
6. Do not modify `vendor/`, except to update a third-party component as a whole.

## Code style

- **C++17**, no exceptions, no RTTI, no thread-safe statics. **No heap allocation** outside the UI library's own heap.
- Fixed-size buffers with `static_assert` on their sizes; large buffers belong in a dedicated RAM region (the main stack is small, see [[Memory and Flash Layout]]).
- Follow the surrounding code: naming, brace style, short comments that explain *why*.
- A failure must be visible: return a status and show a message. Missing data is shown as missing.
- Hardware state is changed only after the change is confirmed to be valid; a refused change leaves the old state in place.
- Keep the main loop responsive: long work (file writes, decoding) is done in slices.

## How changes reach a release

See [[Releases and Versioning]] for application, language, Recovery and Wireless Module packages. [Translation guide](https://github.com/bve/OpenOSC/blob/main/docs/TRANSLATING.md)

## License

The public OpenOSC project is distributed under GPL-3.0. Review the [MIT agreement for new contributions](https://github.com/bve/OpenOSC/blob/main/CONTRIBUTING.md#contribution-licensing) before opening a pull request.
