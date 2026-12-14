// Run with: node tests/test_api_transport.js
// Exercises the JS/API boundary without a device, live server or credentials.
"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const calls = [];
const context = {
    Qt: { include() {} },
    console: { log() {} },
    QMLUtils: {
        apiUrl() { return "https://example.invalid/api/"; },
        apiPost(url, body, user, password, cb) {
            calls.push({url, body: JSON.parse(body), user, password});
            cb(200, "application/json",
                JSON.stringify({status: 0, content: {session_id: "TEST_SID", api_level: 6}}), "");
        }
    }
};
vm.createContext(context);
vm.runInContext(fs.readFileSync(path.join(__dirname, "../qml/ttrss/models/tinytinyrss.js"), "utf8"), context);
const cases = [
    ["valid JSON", {status:200, contentType:"application/json", responseText:'{"status":0,"content":{"x":1}}'}, x => x.successful && x.content.x === 1],
    ["blocked redirect", {status:302, transportError:"API_REDIRECT_BLOCKED"}, x => !x.successful && x.errorMessage === "API_REDIRECT_BLOCKED"],
    ["no header", {status:0, contentType:null, responseText:""}, x => !x.successful],
    ["malformed JSON", {status:200, contentType:"application/json", responseText:"TEST_SECRET"}, x => !x.successful && !x.errorMessage.includes("TEST_SECRET")],
    ["server error", {status:200, contentType:"application/json", responseText:'{"status":1,"content":{"error":"LOGIN_ERROR"}}'}, x => !x.successful && x.errorMessage === "Error: LOGIN_ERROR"],
    ["HTML response", {status:401, contentType:"text/html", responseText:"TEST_SECRET"}, x => !x.successful && !x.errorMessage.includes("TEST_SECRET")]
];
for (const [name, input, check] of cases) {
    assert.ok(check(context.process_readyState(input)), name);
    console.log("PASS", name);
}
context.initState(false);
context.setLoginDetails("test@example.invalid", "test-password", "https://example.invalid");
context.setHttpAuthInfo("basic-test", "basic-password");
let ok = false;
context.login(success => { ok = success; });
assert.ok(ok);
assert.equal(calls.length, 1);
assert.deepEqual(calls[0], {
    url: "https://example.invalid/api/",
    body: {op:"login", user:"test@example.invalid", password:"test-password"},
    user:"basic-test", password:"basic-password"
});
console.log("PASS mock login and HTTP auth");
