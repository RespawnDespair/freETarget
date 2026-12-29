#include "http_api.h"
#include "app.h"
#include "measure.h"
#include "../web_files.h"
#include <Arduino.h>
#include "esp_http_server.h"

#define LONGEST_REQUEST 24576             // a card with twenty targets
#define LONGEST_PHOTO 100000

static esp_err_t send_json(httpd_req_t* r, const std::string& s)
{
  httpd_resp_set_type(r, "application/json");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_send(r, s.data(), s.size());
}

// The page comes from the leading target and also asks us. Other pages in the browser may not read our answers.
static void allow_leader(httpd_req_t* r)
{
  static char origin[64];                     // has to stay until the answer is sent; there is one server task
  if ( httpd_req_get_hdr_value_str(r, "Origin", origin, sizeof(origin)) == ESP_OK )
  {
    Lock lock;
    if ( target->link.allows(origin) )
    {
      httpd_resp_set_hdr(r, "Access-Control-Allow-Origin", origin);
      httpd_resp_set_hdr(r, "Vary", "Origin");
    }
  }
}

static uint32_t argument(httpd_req_t* r, const char* name, uint32_t otherwise)
{
  char query[64], value[16];
  if ( (httpd_req_get_url_query_str(r, query, sizeof(query)) != ESP_OK) || (httpd_query_key_value(query, name, value, sizeof(value)) != ESP_OK) )
  {
    return otherwise;
  }
  return strtoul(value, NULL, 10);
}

static esp_err_t get_state(httpd_req_t* r)
{
  allow_leader(r);
  std::string s;
  {
    Lock lock;
    if ( argument(r, "rev", 0) != target->rev() )
    {
      s = target->state();
    }
  }
  if ( s.empty() )
  {
    httpd_resp_set_status(r, "204 No Content");
    return httpd_resp_send(r, NULL, 0);
  }
  return send_json(r, s);
}

// ESP_ERR_INVALID_SIZE: too long, and that has been answered.
static esp_err_t receive(httpd_req_t* r, size_t most, std::string& body)
{
  if ( r->content_len > most )
  {
    httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "too long");
    return ESP_ERR_INVALID_SIZE;
  }
  body.assign(r->content_len, ' ');
  for (size_t done = 0; done != body.size(); )
  {
    int n = httpd_req_recv(r, &body[done], body.size() - done);
    if ( n <= 0 )
    {
      return ESP_FAIL;
    }
    done += n;
  }
  return ESP_OK;
}

static esp_err_t send_answer(httpd_req_t* r, const std::string& answer)
{
  if ( answer.find("\"ok\":true") == std::string::npos )
  {
    httpd_resp_set_status(r, "400 Bad Request");
  }
  return send_json(r, answer);
}

static esp_err_t get_history(httpd_req_t* r)
{
  allow_leader(r);
  uint32_t    limit = argument(r, "limit", 20), before = argument(r, "before", 0);
  std::string s;
  {
    Pause pause;
    s = target->history(before, limit < 20 ? limit : 20);
  }
  return send_json(r, s);
}

static esp_err_t get_cards(httpd_req_t* r)
{
  allow_leader(r);
  std::string s;
  {
    Lock lock;
    s = target->own_cards();
  }
  return send_json(r, s);
}

static esp_err_t get_mics(httpd_req_t* r)
{
  allow_leader(r);
  std::string s;
  {
    Lock lock;
    s = target->mics(remap(measure_pins(), target->settings.mic_order.c_str()), app_restarts(), app_last_reset());
  }
  return send_json(r, s);
}

static esp_err_t post_action(httpd_req_t* r)
{
  allow_leader(r);
  std::string body, answer;
  if ( esp_err_t e = receive(r, LONGEST_REQUEST, body) )
  {
    return (e == ESP_ERR_INVALID_SIZE) ? ESP_OK : e;
  }
  {
    Pause pause;
    answer = target->act(body, uptime_ms());
  }
  return send_answer(r, answer);
}

static esp_err_t post_link(httpd_req_t* r)
{
  std::string body, answer;
  if ( esp_err_t e = receive(r, 512, body) )
  {
    return (e == ESP_ERR_INVALID_SIZE) ? ESP_OK : e;
  }
  {
    Lock lock;
    answer = target->linked(body, uptime_ms());
    measure_tag(target->session.tag());
  }
  return send_answer(r, answer);
}

static esp_err_t post_photo(httpd_req_t* r)
{
  allow_leader(r);
  std::string jpeg, answer;
  if ( esp_err_t e = receive(r, LONGEST_PHOTO, jpeg) )
  {
    return (e == ESP_ERR_INVALID_SIZE) ? ESP_OK : e;
  }
  {
    Pause pause;
    answer = target->add_photo(jpeg);
  }
  return send_answer(r, answer);
}

static esp_err_t get_photo(httpd_req_t* r)
{
  allow_leader(r);
  std::string s;
  {
    Pause pause;
    s = target->photo(argument(r, "id", 0));
  }
  if ( s.empty() )
  {
    return httpd_resp_send_404(r);
  }
  httpd_resp_set_type(r, "image/jpeg");
  httpd_resp_set_hdr(r, "Cache-Control", "max-age=31536000, immutable");      // a number is never used again, so it is read, and the target deaf, only once per phone
  return httpd_resp_send(r, s.data(), s.size());
}

static esp_err_t get_recordings(httpd_req_t* r)
{
  allow_leader(r);
  httpd_resp_set_type(r, "application/x-ndjson");
  httpd_resp_set_hdr(r, "Content-Disposition", "attachment; filename=\"recordings.jsonl\"");
  std::vector<uint32_t> ids;
  {
    Lock lock;
    ids = target->recordings();
  }
  for (uint32_t id : ids)
  {
    std::string s;
    {
      Pause pause;
      s = target->recording(id);
    }
    s += "\n";
    if ( (s.size() > 1) && (httpd_resp_send_chunk(r, s.data(), s.size()) != ESP_OK) )
    {
      return ESP_FAIL;
    }
  }
  return httpd_resp_send_chunk(r, NULL, 0);
}

static esp_err_t get_file(httpd_req_t* r)
{
  size_t length = strcspn(r->uri, "?");
  for (const WebFile& f : WEB_FILES)
  {
    if ( (strlen(f.path) != length) || strncmp(f.path, r->uri, length) )
    {
      continue;
    }
    httpd_resp_set_hdr(r, "ETag", f.etag);
    httpd_resp_set_hdr(r, "Cache-Control", "no-cache");
    char known[40];
    if ( (httpd_req_get_hdr_value_str(r, "If-None-Match", known, sizeof(known)) == ESP_OK) && strstr(known, f.etag) )
    {
      httpd_resp_set_status(r, "304 Not Modified");
      return httpd_resp_send(r, NULL, 0);
    }
    httpd_resp_set_type(r, f.type);
    httpd_resp_set_hdr(r, "Content-Encoding", "gzip");
    return httpd_resp_send(r, (const char*)f.data, f.size);
  }
  return httpd_resp_send_404(r);
}

void http_begin()
{
  const struct { const char* uri; httpd_method_t method; esp_err_t (*handler)(httpd_req_t*); } all[] = {
    {"/api/state", HTTP_GET, get_state},     {"/api/action", HTTP_POST, post_action},        {"/api/history", HTTP_GET, get_history},
    {"/api/mics", HTTP_GET, get_mics},       {"/api/recordings", HTTP_GET, get_recordings},  {"/api/cards", HTTP_GET, get_cards},
    {"/api/photo", HTTP_GET, get_photo},     {"/api/photo", HTTP_POST, post_photo},      {"/api/link", HTTP_POST, post_link},
    {"/*", HTTP_GET, get_file},
  };
  httpd_handle_t server = NULL;
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.core_id = 0;
  config.stack_size = 10240;
  config.max_open_sockets = 9;
  config.max_uri_handlers = sizeof(all) / sizeof(all[0]);     // 8 by itself: one more and the board would not start
  config.lru_purge_enable = true;
  config.uri_match_fn = httpd_uri_match_wildcard;
  ESP_ERROR_CHECK(httpd_start(&server, &config));
  for (const auto& a : all)
  {
    httpd_uri_t u = {};
    u.uri = a.uri, u.method = a.method, u.handler = a.handler;
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &u));
  }
}
