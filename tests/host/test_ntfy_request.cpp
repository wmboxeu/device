#include "check.h"
#include "ntfy_request.h"

using namespace esphome::wmbox;

namespace {
NtfyMessage msg() {
  NtfyMessage m;
  m.rule = 4;
  m.title = "Możliwy wyciek";
  m.body = "Woda: \"kuchnia\"\nlinia 2";
  m.priority = 3;
  m.tag = "droplet";
  return m;
}
}  // namespace

TEST(ntfy_base64) {
  CHECK_EQ(base64_encode(""), "");
  CHECK_EQ(base64_encode("f"), "Zg==");
  CHECK_EQ(base64_encode("fo"), "Zm8=");
  CHECK_EQ(base64_encode("foo"), "Zm9v");
  CHECK_EQ(base64_encode("jan:hasło"), "amFuOmhhc8WCbw==");
}

TEST(ntfy_request_url_and_auth) {
  NtfyConfig c;
  c.topic = "dom";
  NtfyRequest r = ntfy_request(c, msg(), false, "");
  CHECK_EQ(r.url, "https://ntfy.sh/");
  CHECK(r.tls);
  CHECK_EQ(r.auth, "");
  c.server = "http://10.0.0.2:81/ntfy";
  c.password = "tk_abc";
  r = ntfy_request(c, msg(), false, "");
  CHECK_EQ(r.url, "http://10.0.0.2:81/ntfy/");
  CHECK(!r.tls);
  CHECK_EQ(r.auth, "Bearer tk_abc");  // bez użytkownika: token
  c.user = "jan";
  c.password = "hasło";
  r = ntfy_request(c, msg(), false, "");
  CHECK_EQ(r.auth, "Basic amFuOmhhc8WCbw==");
}

TEST(ntfy_request_body) {
  NtfyConfig c;
  c.topic = "dom";
  NtfyRequest r = ntfy_request(c, msg(), false, "http://192.168.1.5/");
  CHECK_EQ(r.body,
           "{\"topic\":\"dom\",\"title\":\"Możliwy wyciek\",\"message\":\"Woda: \\\"kuchnia\\\"\\nlinia 2\","
           "\"priority\":3,\"tags\":[\"droplet\"],\"click\":\"http://192.168.1.5/\"}");
  NtfyMessage m = msg();
  m.tag = "";
  r = ntfy_request(c, m, false, "");
  CHECK_EQ(r.body, "{\"topic\":\"dom\",\"title\":\"Możliwy wyciek\",\"message\":\"Woda: \\\"kuchnia\\\"\\nlinia 2\","
                   "\"priority\":3}");
}

TEST(ntfy_quiet_priority) {
  CHECK_EQ(quiet_priority(3, true), 2);
  CHECK_EQ(quiet_priority(2, true), 2);
  CHECK_EQ(quiet_priority(1, true), 1);
  CHECK_EQ(quiet_priority(4, true), 4);  // wysoki i pilny dzwonią także w nocy
  CHECK_EQ(quiet_priority(5, true), 5);
  CHECK_EQ(quiet_priority(3, false), 3);
  NtfyConfig c;
  c.topic = "dom";
  const NtfyRequest r = ntfy_request(c, msg(), true, "");
  CHECK(r.body.find("\"priority\":2") != std::string::npos);
}

TEST(ntfy_result_classification) {
  CHECK(ntfy_outcome(NtfyResult{NtfyError::NONE, 200}) == NtfyOutcome::SENT);
  CHECK(ntfy_outcome(NtfyResult{NtfyError::NONE, 403}) == NtfyOutcome::REJECTED);
  CHECK(ntfy_outcome(NtfyResult{NtfyError::NONE, 404}) == NtfyOutcome::REJECTED);
  CHECK(ntfy_outcome(NtfyResult{NtfyError::NONE, 429}) == NtfyOutcome::LIMITED);
  CHECK(ntfy_outcome(NtfyResult{NtfyError::NONE, 502}) == NtfyOutcome::RETRY);
  CHECK(ntfy_outcome(NtfyResult{NtfyError::NONE, 408}) == NtfyOutcome::RETRY);
  CHECK(ntfy_outcome(NtfyResult{NtfyError::CONNECT, 0}) == NtfyOutcome::RETRY);
  CHECK(ntfy_outcome(NtfyResult{NtfyError::MEMORY, 0}) == NtfyOutcome::NO_MEMORY);
  CHECK_EQ(ntfy_error_text(NtfyResult{NtfyError::CONNECT, 0}), "brak połączenia z serwerem");
  CHECK_EQ(ntfy_error_text(NtfyResult{NtfyError::NO_ANSWER, 0}), "brak odpowiedzi serwera");
  CHECK_EQ(ntfy_error_text(NtfyResult{NtfyError::MEMORY, 0}), "za mało pamięci");
  CHECK_EQ(ntfy_error_text(NtfyResult{NtfyError::NONE, 401}), "złe hasło lub brak uprawnień");
  CHECK_EQ(ntfy_error_text(NtfyResult{NtfyError::NONE, 403}), "złe hasło lub brak uprawnień");
  CHECK_EQ(ntfy_error_text(NtfyResult{NtfyError::NONE, 429}), "przekroczony limit wiadomości serwera");
  CHECK_EQ(ntfy_error_text(NtfyResult{NtfyError::NONE, 400}), "serwer odrzucił wiadomość (400)");
  CHECK_EQ(ntfy_error_text(NtfyResult{NtfyError::NONE, 503}), "błąd serwera (503)");
  CHECK_EQ(ntfy_error_text(NtfyResult{NtfyError::NONE, 200}), "");
}
