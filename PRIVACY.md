# FelisTTRSS privacy

FelisTTRSS does not include analytics, advertising SDKs or telemetry.

The server address and login credentials are stored in an owner-only
Sailfish Secrets device-lock secret. Upgrades migrate existing credentials
after verifying secure storage read-back. The app configuration retains
only opaque references and preferences; it is no longer included in the
Harbour backup manifest. Older backups may still contain plaintext credentials
and should be removed or protected separately. Credentials are used only
to connect to the configured HTTPS Tiny Tiny RSS API.

Article and feed content can cause network requests to the configured Tiny Tiny
RSS server and to websites referenced by feeds, for example when feed icons,
article images or a web article are loaded.

The embedded browser stores cookies, site data and cache in the application's
own WebView profile. Settings contains a one-shot option to clear cookies,
site data and browser cache.

FelisTTRSS does not send article URLs through a FelisTTRSS-operated or
third-party image proxy.

Questions and bug reports can be submitted at:
https://github.com/MiPal666/FelisTTRSS/issues

The browser disk HTTP cache is configured with a 32 MiB target. Site storage
is separate. In case of repeated incomplete starts, a browser profile may be
moved aside for recovery; at most one recent recovery profile is retained for
up to seven days, with cleanup attempted at application startup. Browser
recovery does not modify the account credentials or app preferences.
