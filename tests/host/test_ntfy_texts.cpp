#include <cmath>

#include "check.h"
#include "ntfy_texts.h"

using namespace esphome::wmbox;

TEST(ntfy_texts_keys_and_defaults) {
  TextId id;
  CHECK(text_id("silent", id));
  CHECK(id == TextId::SILENT);
  CHECK(text_id("t_summary", id));
  CHECK(id == TextId::T_SUMMARY);
  CHECK(!text_id("nope", id));
  for (size_t i = 0; i < NT_TEXT_COUNT; i++) {
    const auto t = static_cast<TextId>(i);
    TextId back;
    CHECK(text_id(text_key(t), back));  // każdy klucz jest unikalny i wraca do siebie
    CHECK(back == t);
    CHECK(std::string(text_default(t)).size() > 0);
  }
  NtfyTexts texts;
  CHECK_EQ(texts.get(TextId::SILENT), std::string("{meter}: brak telegramów od {hours} h."));
  texts.text[static_cast<size_t>(TextId::SILENT)] = "{meter}: no telegrams for {hours} h.";
  CHECK_EQ(texts.get(TextId::SILENT), std::string("{meter}: no telegrams for {hours} h."));
}

TEST(ntfy_render) {
  CHECK_EQ(render_text("{meter}: {value} {unit} ({value})", {{"meter", "Woda"}, {"value", "1,5"}, {"unit", "m³"}}),
           "Woda: 1,5 m³ (1,5)");
  CHECK_EQ(render_text("{nieznane} {", {{"meter", "x"}}), "{nieznane} {");
  CHECK_EQ(render_text("bez pól", {}), "bez pól");
}

TEST(ntfy_number_format) {
  CHECK_EQ(format_ntfy_number(0.345, ","), "0,345");
  CHECK_EQ(format_ntfy_number(12.5, ","), "12,5");
  CHECK_EQ(format_ntfy_number(12.3456, "."), "12.35");
  CHECK_EQ(format_ntfy_number(250.04, "."), "250");
  CHECK_EQ(format_ntfy_number(1234.6, ","), "1235");
  CHECK_EQ(format_ntfy_number(3.0, ","), "3");
  CHECK_EQ(format_ntfy_number(-0.0001, ","), "0");
  CHECK_EQ(format_ntfy_number(NAN, ","), "?");
}

TEST(ntfy_unit_text) {
  CHECK_EQ(ntfy_unit("m3"), "m³");
  CHECK_EQ(ntfy_unit("kwh"), "kWh");
  CHECK_EQ(ntfy_unit("c"), "°C");
  CHECK_EQ(ntfy_unit("v"), "V");
  CHECK_EQ(ntfy_unit("hca"), "");
  CHECK_EQ(ntfy_unit("lux"), "lux");
}

TEST(ntfy_texts_input_and_blob) {
  NtfyTexts t;
  std::vector<std::pair<std::string, std::string>> in = {
      {"silent", "{meter}: no telegrams for {hours} h."}, {"bogus", "x"}, {"t_ok", ""}};
  CHECK_EQ(apply_ntfy_texts("en", ".", in, t), "");
  CHECK_EQ(t.lang, "en");
  CHECK_EQ(t.decimal, ".");
  CHECK_EQ(t.get(TextId::SILENT), std::string("{meter}: no telegrams for {hours} h."));
  CHECK_EQ(t.get(TextId::T_OK), std::string(text_default(TextId::T_OK)));  // pusty = domyślny
  CHECK_EQ(apply_ntfy_texts("english", ".", in, t), "Niepoprawne teksty powiadomień.");
  CHECK_EQ(apply_ntfy_texts("en", ";", in, t), "Niepoprawne teksty powiadomień.");
  std::vector<std::pair<std::string, std::string>> long_text = {{"silent", std::string(201, 'a')}};
  CHECK_EQ(apply_ntfy_texts("en", ".", long_text, t), "Niepoprawne teksty powiadomień.");
  std::vector<std::pair<std::string, std::string>> ctrl = {{"silent", "a\nb"}};
  CHECK_EQ(apply_ntfy_texts("en", ".", ctrl, t), "Niepoprawne teksty powiadomień.");
  CHECK_EQ(t.lang, "en");  // t bez zmian po błędzie
  CHECK_EQ(t.get(TextId::SILENT), std::string("{meter}: no telegrams for {hours} h."));

  const auto blob = encode_ntfy_texts(t);
  NtfyTexts d;
  CHECK(decode_ntfy_texts(blob.data(), blob.size(), d));
  CHECK_EQ(d.lang, "en");
  CHECK_EQ(d.decimal, ".");
  CHECK_EQ(d.get(TextId::SILENT), t.get(TextId::SILENT));
  CHECK_EQ(d.get(TextId::FLOW), std::string(text_default(TextId::FLOW)));
  CHECK(!decode_ntfy_texts(blob.data(), blob.size() - 1, d));
}
