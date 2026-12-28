#include "ntfy_request.h"

#include "json_writer.h"

namespace esphome::wmbox {

std::string base64_encode(const std::string &s) {
  static const char *const ABC = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve((s.size() + 2) / 3 * 4);
  size_t i = 0;
  while (i + 2 < s.size()) {
    const uint32_t v = (static_cast<uint8_t>(s[i]) << 16) | (static_cast<uint8_t>(s[i + 1]) << 8) |
                       static_cast<uint8_t>(s[i + 2]);
    out += ABC[(v >> 18) & 63];
    out += ABC[(v >> 12) & 63];
    out += ABC[(v >> 6) & 63];
    out += ABC[v & 63];
    i += 3;
  }
  const size_t rest = s.size() - i;
  if (rest > 0) {
    uint32_t v = static_cast<uint8_t>(s[i]) << 16;
    if (rest == 2)
      v |= static_cast<uint8_t>(s[i + 1]) << 8;
    out += ABC[(v >> 18) & 63];
    out += ABC[(v >> 12) & 63];
    out += rest == 2 ? ABC[(v >> 6) & 63] : '=';
    out += '=';
  }
  return out;
}

uint8_t quiet_priority(uint8_t priority, bool quiet) {
  if (!quiet || priority >= 4 || priority <= 1)
    return priority;
  return 2;
}

NtfyRequest ntfy_request(const NtfyConfig &c, const NtfyMessage &m, bool quiet, const std::string &click) {
  NtfyRequest r;
  r.url = c.server + "/";  // publikacja JSON-em: zawsze na adres główny, temat w treści
  r.tls = c.server.compare(0, 8, "https://") == 0;
  if (!c.user.empty())
    r.auth = "Basic " + base64_encode(c.user + ":" + c.password);
  else if (!c.password.empty())
    r.auth = "Bearer " + c.password;
  JsonWriter w;
  w.begin_object();
  w.key("topic").str_value(c.topic);
  w.key("title").str_value(m.title);
  w.key("message").str_value(m.body);
  w.key("priority").int_value(quiet_priority(m.priority, quiet));
  if (!m.tag.empty())
    w.key("tags").begin_array().str_value(m.tag).end_array();
  if (!click.empty())
    w.key("click").str_value(click);
  w.end_object();
  r.body = w.str();
  return r;
}

NtfyOutcome ntfy_outcome(const NtfyResult &r) {
  switch (r.error) {
    case NtfyError::MEMORY:
      return NtfyOutcome::NO_MEMORY;
    case NtfyError::CONNECT:
    case NtfyError::NO_ANSWER:
      return NtfyOutcome::RETRY;
    case NtfyError::NONE:
      break;
  }
  if (r.status >= 200 && r.status < 300)
    return NtfyOutcome::SENT;
  if (r.status == 429)
    return NtfyOutcome::LIMITED;
  if (r.status >= 400 && r.status < 500 && r.status != 408)
    return NtfyOutcome::REJECTED;
  return NtfyOutcome::RETRY;
}

std::string ntfy_error_text(const NtfyResult &r) {
  switch (r.error) {
    case NtfyError::CONNECT:
      return "brak połączenia z serwerem";
    case NtfyError::NO_ANSWER:
      return "brak odpowiedzi serwera";
    case NtfyError::MEMORY:
      return "za mało pamięci";
    case NtfyError::NONE:
      break;
  }
  if (r.status >= 200 && r.status < 300)
    return "";
  if (r.status == 401 || r.status == 403)
    return "złe hasło lub brak uprawnień";
  if (r.status == 429)
    return "przekroczony limit wiadomości serwera";
  if (r.status >= 400 && r.status < 500)
    return "serwer odrzucił wiadomość (" + std::to_string(r.status) + ")";
  return "błąd serwera (" + std::to_string(r.status) + ")";
}

}  // namespace esphome::wmbox
