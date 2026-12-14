# Building FelisTTRSS

FelisTTRSS is built with the Sailfish SDK / `sfdk`.

From the project directory:

```sh
sfdk config --push no-fix-version
rm -f .sfdk/spec
sfdk build
```

For version 1.0.0 the expected RPM name is:

```text
harbour-felisttrss-1.0.0-1.<arch>.rpm
```

The application requires the Sailfish WebView components. Package dependencies
are declared in `rpm/harbour-felisttrss.yaml` and the generated spec file.
The RPM build refreshes the Czech and English translation catalogs before Qt
embeds them into the executable. The other upstream catalogs are retained.

## 1.0.1 development checkpoint

The initial security test build uses version `1.0.1-0.1`; it is not a release.
The JavaScript API boundary can be tested locally without Sailfish SDK:

```sh
node tests/test_api_transport.js
```

This does not test Qt networking, the TLS backend, certificate validation or
redirect rejection on the wire. Before proceeding with credential migration,
build and install the development RPM on Sailfish OS and verify:

- Existing HTTPS account login (manual and automatic), categories, article
  lists, starring and read/unread updates.
- Login to a controlled HTTPS test endpoint with dummy credentials; reject
  HTTP, invalid certificates, and redirects (including same-origin redirects).
- Both 200 JSON and error/network-failure responses release the loading state.
- Article web pages still open and text zoom, back and reload work.
- All article titles use normal font weight; read/unread color distinction is unchanged.
- No sensitive request, response or URL is printed by application logging.

The development checkpoint still uses the legacy credential storage.
Do not consider it a finished security release.

## 1.0.1-0.2 credential migration checkpoint

The 0.1 build passed eight functional device tests on Jolla Phone 2026;
negative TLS/redirect tests are still outstanding. Build 0.2 adds verified
Sailfish Secrets migration and the corrected title font weight.

- Before upgrading, confirm you know the account credentials. Do not copy or
  print the old configuration containing passwords.
- Upgrade directly from 0.1. On first launch, unlock the device storage if
  prompted. Verify login, restart and verify automatic login again.
- Check that the config contains no keys named servername, username, password,
  httpauthusername or httpauthpassword. Print key names only, never values.
- Check app directory mode 0700 and config file mode 0600.
- Verify Save of an unchanged account and, using a disposable test account,
  changed credentials and failed/cancelled secret access. Failed storage must
  never permit network login or silently return to plaintext storage.
- Confirm normal font weight and that read articles disappear from Unread,
  appear in All, and Read later is unaffected.
- Old backups and filesystem snapshots are not automatically erased.
  A rollback to 0.1 requires re-entering credentials; it stores them in plaintext.

## 1.0.1-0.3 browser recovery checkpoint

0.2 device inspection passed: config directory 0700, config 0600, legacy
credential keys absent, activeCredentialId present, pending/retired IDs absent.

0.3 restores selected recovery code from 65cc8c4 without private diagnostics.
It resets the Gecko preferences marker if the profile is missing; after three
consecutive incomplete startups it can move the existing profile aside before
resetting the marker. A normal shutdown or five seconds of responsive main UI
clears the startup guard. Only one instance may own the profile. Old recovery
profiles are pruned on launch (at most one recent backup, seven-day retention;
cleanup failures are logged without paths). The Gecko HTTP disk cache target
is 32 MiB, not a hard limit on total browser storage.

Test normal launch, article navigation, reload, zoom, external browser,
site-data clearing on next internal browser launch, and profile recovery after
removing only the app's cache while fully stopped. Verify the Secrets account
and settings are unaffected. Verify actual Gecko cache preferences on-device.
Test three incomplete startups and retention with disposable profiles only;
never deliberately damage the user's live profile. TLS/redirect negative tests
and credential replacement/failure cases remain outstanding.

## Negative TLS test (local fixture)

`tests/tls_rejection_fixture.py` runs on the phone with Python 3 and OpenSSL.
It binds only to 127.0.0.1:18443, generates a fresh self-signed certificate
with the correct IP SAN, and never modifies system trust. Use only a dummy
account (both API and HTTP Basic Auth fields must contain no real credentials).
Before changing the app account, confirm that you can re-enter your real
account afterwards. First try an explicit HTTP URL: Save must be disabled.
Then save https://127.0.0.1:18443 with dummy credentials and attempt login.
The client must show a network/TLS error and the fixture must not report any
HTTP POST. This alone does not test redirects or TLS 1.0/1.1. Stop the fixture
and restore the original account when finished. Do not install the test
certificate in any trust store.

## Standalone production transport regression probe

From the repository root with the Sailfish SDK target already configured:

```sh
sfdk build-shell sh -c 'mkdir -p tests/.transport-build && cd tests/.transport-build && qmake ../transport_probe.pro && make -j2'
```

Copy tests/.transport-build/felisttrss-transport-probe and tests/transport_regression.py to the test device. Run as the normal user:

```sh
python3 ~/transport_regression.py ~/felisttrss-transport-probe
```

The probe compiles the actual qmlutils.cpp and mynetworkmanager.cpp without
Settings or Secrets. It only uses dummy credentials and loopback endpoints.
The disposable CA is trusted inside the probe process only. The Python runner
checks trusted TLS, untrusted CA rejection, four redirect codes in two scenarios,
and TLS 1.0/1.1 rejection with positive fixture handshakes. A skipped legacy
protocol is inconclusive, not a pass. No probe binary is included in the RPM.

## Isolated Secrets state-machine regression probe

```sh
sfdk build-shell sh -c 'mkdir -p tests/.secrets-build && cd tests/.secrets-build && qmake ../secrets_probe.pro && make -j2'
```

Copy tests/.secrets-build/felisttrss-secrets-probe to the device and run it as the normal user. It compiles Settings with a test-only secret namespace (FelisTTRSS-test/account-), uses a temporary XDG_CONFIG_HOME, and never opens the production configuration. The service may request device authentication. It verifies replacement and physical deletion, simulated journal interruption before and after the active pointer is published, invalid journal fail-closed behavior, missing secret fail-closed behavior, retry, and cleanup. It does not stop the system daemon or simulate a real power loss. Failed initial controls invalidate dependent tests. Never ship this probe in an RPM.

## Packaged version display (0.5 onward)

The RPM install step writes `/usr/share/harbour-felisttrss/version` from the final RPM version and release macros. About reads this packaged value via the application version property. Non-RPM builds fall back to the compile-time value. This prevents a reused object file from displaying the previous RPM release. Verify after a complete app restart:

```sh
rpm -q --qf '%{VERSION}-%{RELEASE}\n' harbour-felisttrss
cat /usr/share/harbour-felisttrss/version
```

Both values and About must match. The temporary version labels in pull-down menus have been removed.

## Intermittent launch/exit diagnostics

When the app cannot reopen from the launcher, run `python3 ~/lifecycle_probe.py`
**before** restarting Lipstick, then repeat after restart. Also capture a normal
closed state for comparison. Optional `--watch 300` records PID/lock/marker
changes for five minutes while manually opening and closing the app. No root,
configuration contents, credential values, raw command lines, network requests,
or process termination are used. The output shows process parents, wait channels,
thread counts, deleted executable status and profile-lock PID. A snapshot cannot
by itself establish whether the fault is in the app, launcher, or sandbox.

## 1.0.1-1 release validation

The development builds passed 12/12 production transport cases and 10/10
isolated production Secrets cases on Jolla Phone 2026, plus the maintainer's
functional and browser profile recovery checks. Journal interruptions were
simulated, not actual power loss or a Secrets daemon outage. Sustained cache
eviction, independent cookie/site-storage removal, age-only backup expiry and
notification layout are not independently verified. An intermittent launcher
reopen issue remains documented in README.md; do not disable Sailjail or remove
the profile lock. The 1.0.1-1 package itself still requires final installation
and smoke testing before distribution.
