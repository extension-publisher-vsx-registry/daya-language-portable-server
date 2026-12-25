# Accessibility Statement

## Our Commitment
We are committed to making **Daya Programming Language & Portable Server** usable and accessible for all developers and end users, including people using assistive technologies such as screen readers and keyboard-only navigation.

## Supported Environments & Features
- **CLI & Terminal (TUI):** Designed with plain-text output options and high-contrast readability in standard terminals and Termux.
- **LSP & Editor Integration:** Compatible with screen-reader-friendly editors such as VS Code and Open VSX-compatible IDEs.
- **GUI Backends:** Supports native OS accessibility APIs where available (such as Qt and Toga backends).

## Known Limitations
- Complex visual animations (`anim`) and custom TUI layouts (`tui_modern`) may have limited screen-reader narration depending on the terminal emulator used.
- Using standard CLI flags or plain-text output is recommended when working with screen readers.

## Reporting Accessibility Barriers
If you encounter any accessibility barrier while using Daya, its documentation, or its portable server:
1. Open an issue in this repository and apply the **`accessibility`** label (if available).
2. Describe what you were trying to do, the operating system/terminal/assistive technology you used, and any error or output you received.
3. Screenshots or recordings are completely optional, and you never need to disclose personal or medical information.

We review all accessibility feedback and will work with you on a fix or workaround.
