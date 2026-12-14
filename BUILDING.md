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
