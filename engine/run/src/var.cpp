
// includes

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <string>

#include "common.hpp"
#include "libmy.hpp"
#include "var.hpp"

namespace var {

// variables

Variant_Type Variant;
int  Board_Size;
bool Book;
int  Book_Ply;
int  Book_Margin;
bool Ponder;
bool SMP;
int  Threads;
int  TT_Size;
bool BB;
int  BB_Size;

bool DXP_Server;
std::string DXP_Host;
int  DXP_Port;
bool DXP_Initiator;
int  DXP_Time;
int  DXP_Moves;
bool DXP_Board;
bool DXP_Search;

static std::map<std::string, std::string> Var;

// prototypes

static bool get_bool (const std::string & name);
static int  get_int  (const std::string & name);

// functions

void init() {

   set("variant", "frisian10");
   set("book", "true");
   set("book-ply", "4");
   set("book-margin", "4");
   set("ponder", "false");
   set("threads", "1");
   set("tt-size", "24");
   set("bb-size", "5");

   set("dxp-server", "true");
   set("dxp-host", "127.0.0.1");
   set("dxp-port", "27531");
   set("dxp-initiator", "false");
   set("dxp-time", "5");
   set("dxp-moves", "75");
   set("dxp-board", "false");
   set("dxp-search", "false");

   update();
}

void load(const std::string & file_name) {

   std::ifstream file(file_name);

   if (!file) {
      std::cerr << "unable to open file \"" << file_name << "\"" << std::endl;
      std::exit(EXIT_FAILURE);
   }

   while (true) {

      std::string name;
      file >> name;
      if (file.eof()) break;

      if (name == "#") { // comment

         std::string comment;
         std::getline(file, comment);

         if (file.eof()) {
            std::cerr << "invalid INI file" << std::endl;
            std::exit(EXIT_FAILURE);
         }

         file >> name;
         if (file.eof()) break;
      }

      std::string sep;
      file >> sep;
      if (file.eof() || sep != "=") {
         std::cerr << "invalid INI file" << std::endl;
         std::exit(EXIT_FAILURE);
      }

      std::string value;
      file >> value;
      if (file.eof()) {
         std::cerr << "invalid INI file" << std::endl;
         std::exit(EXIT_FAILURE);
      }

      set(name, value);
   }

   update();
}

void update() {

   std::string variant = get("variant");

   if (variant == "frisian8") {
      Variant = Frisian; Board_Size = 8;
   } else if (variant == "frisian10") {
      Variant = Frisian; Board_Size = 10;
   } else if (variant == "frisian12") {
      Variant = Frisian; Board_Size = 12;
   } else if (variant == "maleys10") {
      Variant = Maleys;  Board_Size = 10;
   } else {
      std::cerr << "error: variant = \"" << variant << "\": this engine plays frisian8, frisian10, frisian12, maleys10" << std::endl;
      std::exit(EXIT_FAILURE);
   }

   layout_init(Board_Size);

   Book        = get_bool("book");
   Book_Ply    = get_int("book-ply");
   Book_Margin = get_int("book-margin");
   Ponder      = get_bool("ponder");
   Threads     = get_int("threads");
   SMP         = Threads > 1;
   TT_Size     = 1 << get_int("tt-size");
   BB_Size     = get_int("bb-size");
   BB          = BB_Size > 0;

   DXP_Server    = get_bool("dxp-server");
   DXP_Host      = get("dxp-host");
   DXP_Port      = get_int("dxp-port");
   DXP_Initiator = get_bool("dxp-initiator");
   DXP_Time      = get_int("dxp-time");
   DXP_Moves     = get_int("dxp-moves");
   DXP_Board     = get_bool("dxp-board");
   DXP_Search    = get_bool("dxp-search");
}

std::string get(const std::string & name) {

   if (Var.find(name) == Var.end()) {
      std::cerr << "unknown variable: \"" << name << "\"" << std::endl;
      std::exit(EXIT_FAILURE);
   }

   return Var[name];
}

void set(const std::string & name, const std::string & value) {
   Var[name] = value;
}

static bool get_bool(const std::string & name) {

   std::string value = get(name);

   if (value == "true") {
      return true;
   } else if (value == "false") {
      return false;
   } else {
      std::cerr << "not a boolean: variable " << name << " = \"" << value << "\"" << std::endl;
      std::exit(EXIT_FAILURE);
      return false;
   }
}

static int get_int(const std::string & name) {
   return std::stoi(get(name));
}

std::string variant_name() {

   switch (Variant) {
      case Frisian : return "_frisian" + std::to_string(Board_Size);
      case Maleys :  return "_maleys" + std::to_string(Board_Size);
      default :      return "";
   }
}

} // namespace var

