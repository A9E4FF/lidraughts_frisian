// Trainer for the summed-vector evaluation (src/nnet10.hpp).
//
//   trainer --out net.net [--data a.bin --data b.bin ...] [--epochs 20] [--threads 8]
//           [--lr 0.003] [--lr-end 0.0001] [--lambda 0.75] [--scale 0.8]
//           [--init old.net] [--valid 0.02] [--seed 1] [--max-samples N]
//   trainer --init-material out.net     write a material-only net (so the engine can start)
//
// Data files hold nn10::Sample records (written by datagen).  For every position the
// target is  t = lambda * sigmoid(score / scale) + (1 - lambda) * result,  with the
// search score in men (Scan score / 100) and the game result as 1 / 0.5 / 0.
// The network output y (in men) is trained so that sigmoid(y / scale) matches t
// (cross-entropy).  Optimiser: RMSprop on the touched rows only, several threads
// writing into the same weights without locks (Hogwild).
//
// Build: make -C scan/tools trainer

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "nnet10.hpp"

using nn10::Net;
using nn10::Features;
using nn10::Sample;

static const float Eps = 1e-8f;
static const float Decay = 0.999f;

static inline float sigmoid(float x) { return 1.0f / (1.0f + std::exp(-x)); }

struct Settings {
   std::string out;
   std::string init;
   std::vector<std::string> data;
   int epochs = 20;
   int threads = 4;
   float lr = 0.003f;
   float lr_end = 0.0001f;
   float lambda = 0.75f;
   float scale = 0.8f;   // sigmoid scale in men
   float valid = 0.02f;
   unsigned seed = 1;
   long long max_samples = 0;
};

// squared-gradient accumulators, same layout as Net
static Net * G_Net;
static Net * G_Var;
static Settings G_Set;

static inline void update(float & w, float & v, float g, float lr) {
   v = Decay * v + (1.0f - Decay) * g * g;
   w -= lr * g / (std::sqrt(v) + Eps);
}

static float target_of(const Sample & s) {
   float score = float(s.score) / 100.0f;
   float t_search = sigmoid(score / G_Set.scale);
   float t_result = 0.5f + 0.5f * float(s.result);
   return G_Set.lambda * t_search + (1.0f - G_Set.lambda) * t_result;
}

// one training step; returns the loss (cross-entropy, up to a constant)
static float step(const Sample & s, float lr) {

   Features f;
   nn10::extract(nn10::to_raw(s), f);

   float sum[nn10::H];
   float y = G_Net->forward(f, sum);

   float t = target_of(s);
   float p = sigmoid(y / G_Set.scale);
   float gy = (p - t) / G_Set.scale; // d loss / d y

   float act[nn10::H], gs[nn10::H];
   for (int j = 0; j < nn10::H; j++) {
      float a = sum[j];
      bool live = a > 0.0f && a < 1.0f;
      act[j] = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
      gs[j] = live ? gy * G_Net->out[j] : 0.0f;
   }

   // direct terms
   update(G_Net->out_bias, G_Var->out_bias, gy, lr);
   update(G_Net->mat[f.mat], G_Var->mat[f.mat], gy, lr);
   update(G_Net->wolf[f.wolf], G_Var->wolf[f.wolf], gy, lr);
   for (int i = 0; i < f.np; i++) update(G_Net->promo[f.promo[i]], G_Var->promo[f.promo[i]], gy, lr);

   // output weights and bias vector
   for (int j = 0; j < nn10::H; j++) {
      update(G_Net->out[j], G_Var->out[j], gy * act[j], lr);
      update(G_Net->bias[j], G_Var->bias[j], gs[j], lr);
   }

   // rows
   for (int w = 0; w < nn10::Windows; w++) {
      float * row = G_Net->table[w][f.window[w]];
      float * var = G_Var->table[w][f.window[w]];
      for (int j = 0; j < nn10::H; j++) update(row[j], var[j], gs[j], lr);
   }

   for (int i = 0; i < f.nk; i++) {
      float * row = G_Net->king[f.king[i]];
      float * var = G_Var->king[f.king[i]];
      for (int j = 0; j < nn10::H; j++) update(row[j], var[j], gs[j], lr);
   }

   float eps = 1e-7f;
   return -(t * std::log(p + eps) + (1.0f - t) * std::log(1.0f - p + eps));
}

struct Eval_Result {
   double loss = 0.0;
   double mae = 0.0; // mean |y - score| in men, scores capped to +-3 men
   long long n = 0;
};

static Eval_Result validate(const std::vector<Sample> & data, size_t from, size_t to) {

   Eval_Result r;
   for (size_t i = from; i < to; i++) {
      const Sample & s = data[i];
      Features f;
      nn10::extract(nn10::to_raw(s), f);
      float y = G_Net->forward(f);
      float t = target_of(s);
      float p = sigmoid(y / G_Set.scale);
      float eps = 1e-7f;
      r.loss += -(t * std::log(p + eps) + (1.0f - t) * std::log(1.0f - p + eps));
      float sc = std::max(-3.0f, std::min(3.0f, float(s.score) / 100.0f));
      r.mae += std::fabs(std::max(-3.0f, std::min(3.0f, y)) - sc);
      r.n++;
   }
   if (r.n > 0) { r.loss /= r.n; r.mae /= r.n; }
   return r;
}

static bool load_samples(const std::string & file_name, std::vector<Sample> & out, long long limit) {

   std::FILE * f = std::fopen(file_name.c_str(), "rb");
   if (f == nullptr) { std::cerr << "unable to open " << file_name << "\n"; return false; }

   const size_t chunk = 1 << 16;
   std::vector<Sample> buf(chunk);
   while (true) {
      size_t n = std::fread(buf.data(), sizeof(Sample), chunk, f);
      if (n == 0) break;
      out.insert(out.end(), buf.begin(), buf.begin() + n);
      if (limit > 0 && (long long) out.size() >= limit) break;
   }
   std::fclose(f);
   return true;
}

static void randomise(Net & net, unsigned seed) {

   std::mt19937 rng(seed);
   std::normal_distribution<float> small(0.0f, 0.03f);
   std::normal_distribution<float> outw(0.0f, 0.15f);

   for (int w = 0; w < nn10::Windows; w++)
      for (int c = 0; c < nn10::Configs; c++)
         for (int j = 0; j < nn10::H; j++) net.table[w][c][j] = small(rng);

   for (int k = 0; k < nn10::KingRows; k++)
      for (int j = 0; j < nn10::H; j++) net.king[k][j] = small(rng);

   for (int j = 0; j < nn10::H; j++) {
      net.bias[j] = 0.5f;
      net.out[j] = outw(rng);
   }
}

int main(int argc, char * argv[]) {

   Settings & set = G_Set;
   std::string init_material;

   for (int i = 1; i < argc; i++) {
      std::string a = argv[i];
      auto next = [&]() -> std::string {
         if (i + 1 >= argc) { std::cerr << "missing value for " << a << "\n"; std::exit(2); }
         return argv[++i];
      };
      if (a == "--out") set.out = next();
      else if (a == "--data") set.data.push_back(next());
      else if (a == "--epochs") set.epochs = std::atoi(next().c_str());
      else if (a == "--threads") set.threads = std::atoi(next().c_str());
      else if (a == "--lr") set.lr = float(std::atof(next().c_str()));
      else if (a == "--lr-end") set.lr_end = float(std::atof(next().c_str()));
      else if (a == "--lambda") set.lambda = float(std::atof(next().c_str()));
      else if (a == "--scale") set.scale = float(std::atof(next().c_str()));
      else if (a == "--valid") set.valid = float(std::atof(next().c_str()));
      else if (a == "--seed") set.seed = (unsigned) std::atoi(next().c_str());
      else if (a == "--max-samples") set.max_samples = std::atoll(next().c_str());
      else if (a == "--init") set.init = next();
      else if (a == "--init-material") init_material = next();
      else { std::cerr << "unknown option " << a << "\n"; return 2; }
   }

   nn10::init();

   if (!init_material.empty()) {
      Net * net = nn10::net_new();
      nn10::net_init_material(*net);
      if (!nn10::net_save(*net, init_material)) { std::cerr << "cannot write " << init_material << "\n"; return 1; }
      std::cerr << "wrote material-only net " << init_material << "\n";
      return 0;
   }

   if (set.out.empty() || set.data.empty()) {
      std::cerr << "usage: trainer --out net.net --data samples.bin [--data ...] [options]\n"
                   "       trainer --init-material net.net\n";
      return 2;
   }

   // data

   std::vector<Sample> data;
   for (const std::string & file_name : set.data) {
      if (!load_samples(file_name, data, set.max_samples)) return 1;
   }
   std::cerr << data.size() << " samples\n";
   if (data.size() < 1000) { std::cerr << "too few samples\n"; return 1; }

   std::mt19937 rng(set.seed);
   std::shuffle(data.begin(), data.end(), rng);

   size_t n_valid = std::max<size_t>(500, size_t(double(data.size()) * set.valid));
   size_t n_train = data.size() - n_valid;

   // network

   G_Net = nn10::net_new();
   G_Var = nn10::net_new();

   if (!set.init.empty()) {
      std::string error;
      if (!nn10::net_load(*G_Net, set.init, error)) { std::cerr << error << "\n"; return 1; }
      std::cerr << "continuing from " << set.init << "\n";
   } else {
      nn10::net_init_material(*G_Net);
      randomise(*G_Net, set.seed);
   }

   // epochs

   std::vector<size_t> order(n_train);
   for (size_t i = 0; i < n_train; i++) order[i] = i;

   Eval_Result r0 = validate(data, n_train, data.size());
   std::fprintf(stderr, "start: validation loss %.5f, mean error %.3f men\n", r0.loss, r0.mae);

   const long long total_steps = (long long) set.epochs * (long long) n_train;
   std::atomic<long long> done {0};

   for (int epoch = 1; epoch <= set.epochs; epoch++) {

      auto t0 = std::chrono::steady_clock::now();
      std::shuffle(order.begin(), order.end(), rng);

      std::vector<double> loss_sum(set.threads, 0.0);
      std::vector<std::thread> workers;

      for (int th = 0; th < set.threads; th++) {
         workers.emplace_back([&, th]() {
            size_t from = n_train * th / set.threads;
            size_t to = n_train * (th + 1) / set.threads;
            double ls = 0.0;
            for (size_t i = from; i < to; i++) {
               long long k = done.fetch_add(1, std::memory_order_relaxed);
               double frac = double(k) / double(total_steps);
               float lr = float(set.lr_end + 0.5 * (set.lr - set.lr_end) * (1.0 + std::cos(3.14159265358979 * frac)));
               ls += step(data[order[i]], lr);
            }
            loss_sum[th] = ls;
         });
      }
      for (auto & w : workers) w.join();

      double train_loss = 0.0;
      for (double l : loss_sum) train_loss += l;
      train_loss /= double(n_train);

      Eval_Result r = validate(data, n_train, data.size());
      double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      std::fprintf(stderr, "epoch %2d/%d  train loss %.5f  validation loss %.5f  mean error %.3f men  (%.0f s)\n",
                   epoch, set.epochs, train_loss, r.loss, r.mae, secs);

      if (!nn10::net_save(*G_Net, set.out)) { std::cerr << "cannot write " << set.out << "\n"; return 1; }
   }

   std::cerr << "wrote " << set.out << "\n";
   return 0;
}
