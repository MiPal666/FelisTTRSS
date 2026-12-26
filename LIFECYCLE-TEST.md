# FelisTTRSS 1.0.2-0.1 lifecycle experiment

Based on production 1.0.1 and documentation-only main commit d224fe42ba564f56742345eb68388e0d9ebf282b.
Not a released fix. No functional change intended. Do not merge this trace automatically.

Observed 2026-12-20 and 2026-12-26: a live old process without usable cover/window; correct profile lock, ordinary event-loop wait, two Qt windows in the second incident, no focus. Direct compositor raise did not recover it. Killing the process restored the first incident. Second process started 2026-12-24 19:39 CET, not on the failing 26 December launch. Wi-Fi roaming remains an unverified possible trigger.

Trace: ~/.local/share/cz.feliscatus/felisttrss/felisttrss-lifecycle.log (UTC, 0600, max 1 MiB, reset at cap; no raw URLs, credentials, response bodies, network identifiers or article data). UUID distinguishes process starts even when namespace PID is reused. Events may be dropped on file I/O failure or lock contention. Window role 1 = main viewer, 0 = other/early window. Event-filter snapshots are taken before delivery, not proof of compositor mapping. Main visibility/exposed are Qt-side only. Network accessibility is coarse Qt bearer state, not AP roaming. No additional polling, D-Bus permissions, daemon, or recovery mechanism. Existing profile lock/recovery untouched.

Test normal launch, minimize/restore, close/reopen, network changes (Wi-Fi AP roaming and Wi-Fi/mobile transition), close while API active. Compare trace with exact user action times and host PID snapshots; do not infer a cause solely from temporal correlation. Collect log before restarting when possible. Build and device tests required; rollback to original 1.0.1 if regression. No new public release until approved.

## 1.0.2-0.2: guarded explicit quit experiment

Reproduced 26 Dec 2026 at 18:20:46 CET on 0.1: API request started 98 ms before main close, main and secondary surfaces destroyed, last-window-closed twice, secondary surface recreated and shown, no about-to-quit/event-loop-returned; API timeout ~30 s later, host PID 45408 remained. Previous run closed normally despite pending request. Wi-Fi/mobile transitions were part of the manual sequence; exact trigger order unconfirmed.

Sailfish Qt mer-5.6 qwindow.cpp (https://github.com/sailfishos/qtbase/blob/mer-5.6/src/gui/kernel/qwindow.cpp) removes posted Quit events on showing a window. Qt's normal last-window-closed shutdown uses an asynchronous quit event. Cover re-show is a strong candidate for cancellation; exact installed Qt execution path not traced. This experiment explicitly calls QCoreApplication::quit() after a main Close, main hidden surface destruction and lastWindowClosed. Main Show resets close evidence. Ordinary minimization does not qualify. No new timers, kill, changes to profile lock, network requests or authentication. Trace explicit-quit-after-main-close identifies the guard. Test minimize/restore repeatedly, normal close, close during pending refresh and offline/transition, reopen, article browser, no remaining process. Network error presentation is a separate follow-up; model update callbacks currently discard errors. Not a released fix.
