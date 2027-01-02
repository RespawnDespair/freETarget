// The real logic of the target on a computer, one command per line, one answer per line. For fake_target.mjs.
#include "core/target.h"
#include "core/json_codec.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <sstream>

int main(int argc, char** argv)
{
  if ( argc < 3 )
  {
    return 1;
  }
  Store store(argv[1]);
  std::vector<CardFile> cards;
  for (int i = 2; i + 1 < argc; i += 2)
  {
    cards.push_back({argv[i], argv[i + 1]});
  }
  auto start = std::chrono::steady_clock::now();
  const char* mic = getenv("MIC");
  bool ky = mic && std::string(mic) == MIC_KY037_NAME;
  Target t(store, cards, (uint32_t)(start.time_since_epoch().count() / 1000 % 1000000000), ky ? MIC_KY037_NAME : MIC_INMP441_NAME);
  t.load();
  std::string line;
  while ( std::getline(std::cin, line) )
  {
    int64_t up = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count() + 1;
    std::istringstream in(line);
    std::string what;
    in >> what;
    t.tick(up, 0);
    for (std::string recording; t.due(up); ) t.settle(up, recording);
    if ( what == "state" )
    {
      uint32_t rev = 0;
      in >> rev;
      std::cout << (rev == t.rev() ? "" : t.state());
    }
    else if ( what == "act" )     std::cout << t.act(line.substr(4), up);
    else if ( what == "fet" )     std::cout << t.fet(line.substr(4));      // a message of an existing app
    else if ( what == "history" )
    {
      uint32_t before = 0, limit = 20;
      in >> before >> limit;
      std::cout << t.history(before, limit);
    }
    else if ( what == "cards" )   std::cout << t.own_cards();
    else if ( what == "photo_add" )               // as hexadecimal digits, because these are lines of text
    {
      std::string hex, jpeg;
      in >> hex;
      for (size_t i = 0; i + 1 < hex.size(); i += 2) jpeg += (char)std::stoi(hex.substr(i, 2), nullptr, 16);
      std::cout << t.add_photo(jpeg);
    }
    else if ( what == "photo" )
    {
      uint32_t id = 0;
      in >> id;
      for (unsigned char c : t.photo(id)) std::cout << "0123456789abcdef"[c >> 4] << "0123456789abcdef"[c & 15];
    }
    else if ( what == "linked" )  std::cout << t.linked(line.substr(7), up);                    // a report of the second target
    else if ( what == "report" )                  // report <own address>: what this one tells its leader, after its uptime. Empty: it has none
    {
      std::string address;
      in >> address;
      if ( t.link.follows() ) std::cout << up << ' ' << t.link.ask(t.settings.name_text, address);
    }
    else if ( what == "answer" )                  // answer <address of the leader> <uptime when asked> <json>
    {
      std::string leader, json;
      int64_t     sent = 0;
      in >> leader >> sent;
      std::getline(in, json);
      t.link_answer(json, leader, sent, up);
    }
    else if ( what == "allows" )
    {
      std::string origin;
      in >> origin;
      std::cout << (t.link.allows(origin) ? "yes" : "");
    }
    else if ( what == "restart" ) std::cout << (t.take_network_change() ? "yes" : "");          // the board would
    else if ( what == "mics" )    std::cout << t.mics(0, 0, "none");
    else if ( what == "shot" )    // shot <outcome 1-4> <reason> <x> <y> <mask of microphones that heard it> <how many ms ago>
    {
      int outcome = 1, reason = 0, heard = 15, ago = 0;
      Verdict v;
      in >> outcome >> reason >> v.x >> v.y >> heard >> ago;
      v.outcome = (Outcome)outcome, v.reason = (Reason)reason, v.residual = 0.7, v.heard = v.first = (uint8_t)heard;
      for (int i = 0; i != 4; i++) v.pulses[i] = ky ? ((heard >> i & 1) ? 40 + 9 * i : 0) : (heard >> i & 1) ? 119 : 60;
      if ( !ky && heard ) v.nearest = (int8_t)__builtin_ctz(heard);
      std::cout << (t.sound(v, t.session.tag(), up - ago) ? "{\"ok\":true}" : "{\"ok\":false}");
      t.tick(up, 0);
    }
    std::cout << std::endl;
  }
}
