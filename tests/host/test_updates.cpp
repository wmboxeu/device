#include "check.h"
#include "updates.h"

using namespace esphome::wmbox;

TEST(updates_json_dostepna_wersja) {
  UpdateView v;
  v.state = UpdateState::AVAILABLE;
  v.current = "1.0.0";
  v.latest = "1.1.0";
  v.summary = "Nowe \"sterowniki\"";
  v.release_url = "https://github.com/wmboxeu/device/releases/tag/v1.1.0";
  v.auto_update = true;
  CHECK_EQ(update_json(v),
           "{\"supported\":true,\"state\":\"available\",\"current\":\"1.0.0\",\"latest\":\"1.1.0\","
           "\"summary\":\"Nowe \\\"sterowniki\\\"\",\"release_url\":\"https://github.com/wmboxeu/device/releases/tag/v1.1.0\","
           "\"progress\":null,\"auto\":true}");
}

TEST(updates_json_postep_tylko_przy_instalacji) {
  UpdateView v;
  v.current = "1.0.0";
  v.progress_known = true;
  v.progress_pct = 42;
  v.state = UpdateState::NO_UPDATE;
  CHECK(update_json(v).find("\"progress\":null") != std::string::npos);
  v.state = UpdateState::INSTALLING;
  CHECK(update_json(v).find("\"progress\":42") != std::string::npos);
  v.progress_pct = 250;  // poza zakresem: obcinane do 100
  CHECK(update_json(v).find("\"progress\":100") != std::string::npos);
}

TEST(updates_json_nieznany_stan_i_brak_obslugi) {
  UpdateView v;
  v.current = "1.0.0";
  CHECK(update_json(v).find("\"state\":\"unknown\"") != std::string::npos);
  v.available = false;
  CHECK(update_json(v).find("\"supported\":false") != std::string::npos);
}
