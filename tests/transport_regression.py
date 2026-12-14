#!/usr/bin/env python3
"""Exercise the actual production Qt transport with isolated loopback fixtures."""
import contextlib
import http.server
import pathlib
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import warnings


def openssl(*args):
    subprocess.run(["openssl", *map(str, args)], check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def certificates(root):
    ca, ca_key = root / "ca.pem", root / "ca.key"
    cert, key = root / "server.pem", root / "server.key"
    csr, ext, cfg = root / "server.csr", root / "ext.cnf", root / "ca.cnf"
    cfg.write_text("[req]\nprompt=no\ndistinguished_name=dn\nx509_extensions=ext\n"
                   "[dn]\nCN=FelisTTRSS ephemeral test CA\n"
                   "[ext]\nbasicConstraints=critical,CA:TRUE\n"
                   "keyUsage=critical,keyCertSign,cRLSign\n")
    ext.write_text("basicConstraints=critical,CA:FALSE\n"
                   "subjectAltName=IP:127.0.0.1\n"
                   "keyUsage=critical,digitalSignature,keyEncipherment\n"
                   "extendedKeyUsage=serverAuth\n")
    openssl("req", "-new", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
            "-config", cfg, "-keyout", ca_key, "-out", ca)
    openssl("req", "-new", "-newkey", "rsa:2048", "-nodes", "-subj", "/CN=127.0.0.1",
            "-keyout", key, "-out", csr)
    openssl("x509", "-req", "-in", csr, "-CA", ca, "-CAkey", ca_key,
            "-CAcreateserial", "-days", "1", "-extfile", ext, "-out", cert)
    return ca, cert, key


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.respond()

    def do_POST(self):
        self.rfile.read(int(self.headers.get("Content-Length", "0")))
        self.respond()

    def respond(self):
        self.server.hits.append((self.command, self.path))
        code, location = self.server.response
        self.send_response(code)
        if location:
            self.send_header("Location", location)
        body = b"ok" if code == 200 else b""
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if body:
            self.wfile.write(body)


@contextlib.contextmanager
def endpoint(context=None):
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    server.hits, server.response = [], (200, None)
    if context:
        server.socket = context.wrap_socket(server.socket, server_side=True)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield server, ("https" if context else "http") + "://127.0.0.1:" + str(server.server_port)
    finally:
        server.shutdown()
        server.server_close()
        thread.join()


def server_context(cert, key, version):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = version
    if version != ssl.TLSVersion.TLSv1_2:
        ctx.maximum_version = version
        ctx.set_ciphers("DEFAULT:@SECLEVEL=0")
    ctx.load_cert_chain(str(cert), str(key))
    return ctx


def run(probe, url, ca):
    return subprocess.check_output([probe, url, str(ca)], text=True, timeout=40).strip()


def check(label, passed):
    print(("PASS " if passed else "FAIL ") + label, flush=True)
    return passed


def main():
    if len(sys.argv) != 2:
        print("Usage: python3 transport_regression.py ./felisttrss-transport-probe")
        return 2
    probe = str(pathlib.Path(sys.argv[1]).resolve())
    results, skips = [], 0
    with tempfile.TemporaryDirectory(prefix="felis-transport-") as directory:
        ca, cert, key = certificates(pathlib.Path(directory))
        with endpoint() as (sink, sink_url), endpoint(server_context(cert, key, ssl.TLSVersion.TLSv1_2)) as (server, url):
            output = run(probe, url, ca)
            results.append(check("trusted TLS positive control", output == "200  OK" and server.hits == [("POST", "/api/")]))
            server.hits.clear()
            output = run(probe, url, "-")
            results.append(check("untrusted CA rejected before HTTP", output == "0 API_NETWORK_ERROR NO" and not server.hits))
            for status in (301, 302, 307, 308):
                for label, destination in (("same origin", url + "/target/"), ("HTTP downgrade", sink_url + "/target/")):
                    server.hits.clear()
                    sink.hits.clear()
                    server.response = (status, destination)
                    output = run(probe, url, ca)
                    results.append(check("redirect %d %s" % (status, label),
                                         output == "%d API_REDIRECT_BLOCKED NO" % status
                                         and server.hits == [("POST", "/api/")] and not sink.hits))
        for version in (ssl.TLSVersion.TLSv1, ssl.TLSVersion.TLSv1_1):
            try:
                ctx = server_context(cert, key, version)
            except (ssl.SSLError, ValueError):
                print("SKIP %s: fixture cannot enable legacy TLS" % version.name)
                skips += 1
                continue
            with endpoint(ctx) as (server, url):
                # Prove the fixture actually accepts this protocol before testing rejection.
                try:
                    client = ssl.create_default_context(cafile=str(ca))
                    client.minimum_version = client.maximum_version = version
                    client.set_ciphers("DEFAULT:@SECLEVEL=0")
                    with socket.create_connection(server.server_address, timeout=5) as raw:
                        with client.wrap_socket(raw, server_hostname="127.0.0.1"):
                            pass
                except (ssl.SSLError, OSError, ValueError):
                    print("SKIP %s: legacy TLS positive handshake unavailable" % version.name)
                    skips += 1
                    continue
                output = run(probe, url, ca)
                results.append(check("%s rejected before HTTP" % version.name,
                                     output == "0 API_NETWORK_ERROR NO" and not server.hits))
    print("RESULT: %d/%d passed, %d skipped" % (sum(results), len(results), skips))
    return 0 if all(results) and not skips else 1


if __name__ == "__main__":
    warnings.filterwarnings("ignore", category=DeprecationWarning)
    sys.exit(main())
