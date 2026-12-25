#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <functional>
#include <string>
#include <vector>

// Detector de tonalidad: FFT -> energia por nota (chroma) -> perfiles mayor/menor.
class KeyDetector {
public:
    struct Key { int pc = -1; bool minor = false; };

    void prepare(double sr) {
        rate = sr > 0 ? sr : 44100.0;
        size = rate > 50000 ? 16384 : 8192;
        frame.assign((size_t) size, 0.0f);
        reset();
    }
    void reset() { fill = 0; chroma.fill(0); quiet = 0; active = 0; stable = 0; last = {}; result = {}; done = false; }
    bool locked() const { return done; }          // ya termino de escuchar
    Key key() const { return result; }
    void setManual(int pc, bool minor) { result = { pc, minor }; done = true; }

    // El audio se detuvo: con 2 s escuchados o mas, decide con lo que tiene.
    void silence(double seconds) {
        quiet += seconds;
        if (!locked() && quiet >= 1.5 && active >= 2) { result = best(); done = true; }
    }
    void push(const float* x, int n) {
        for (int i = 0; i < n && !locked(); ++i) {
            frame[(size_t) fill++] = x[i];
            if (fill == size) { analyse(); std::copy(frame.begin() + size / 2, frame.end(), frame.begin()); fill = size / 2; }
        }
    }

    static std::string name(Key k) {
        static const char* n[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
        return k.pc < 0 ? "" : std::string(n[k.pc]) + (k.minor ? "m" : "");
    }
    static Key relative(Key k) { return { (k.pc + (k.minor ? 3 : 9)) % 12, !k.minor }; }
    static std::string camelot(Key k) {
        static const int a[] = { 5,12,7,2,9,4,11,6,1,8,3,10 }, b[] = { 8,3,10,5,12,7,2,9,4,11,6,1 };
        return k.pc < 0 ? "" : std::to_string(k.minor ? a[k.pc] : b[k.pc]) + (k.minor ? "A" : "B");
    }

private:
    static void fft(std::vector<std::complex<float>>& a) {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i) {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1) {
            const auto step = std::polar(1.0f, -6.2831853f / (float) len);
            for (size_t i = 0; i < n; i += len) {
                std::complex<float> w(1, 0);
                for (size_t j = 0; j < len / 2; ++j) {
                    auto u = a[i + j], v = a[i + j + len / 2] * w;
                    a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= step;
                }
            }
        }
    }
    void analyse() {
        double energy = 0;
        for (float s : frame) energy += s * s;
        if (std::sqrt(energy / size) < 0.003) { silence(0.5 * size / rate); return; }
        quiet = 0;

        std::vector<std::complex<float>> a((size_t) size);
        for (int i = 0; i < size; ++i)
            a[(size_t) i] = frame[(size_t) i] * (0.5f - 0.5f * std::cos(6.2831853f * (float) i / (float) size));
        fft(a);
        std::array<double, 12> c {};
        const int lo = std::max(2, (int) (55.0 * size / rate)), hi = std::min(size / 2 - 2, (int) (2000.0 * size / rate));
        for (int i = lo; i <= hi; ++i) {
            const float m = std::abs(a[(size_t) i]), l = std::abs(a[(size_t) i - 1]), r = std::abs(a[(size_t) i + 1]);
            if (m <= l || m < r) continue;               // solo picos
            const float d = l - 2 * m + r;
            const double f = (i + (d != 0 ? 0.5f * (l - r) / d : 0.0f)) * rate / size;
            const int midi = (int) std::lround(69 + 12 * std::log2(f / 440.0));
            c[(size_t) (midi % 12)] += m;
        }
        double sum = 0;
        for (double v : c) sum += v;
        if (sum <= 0) return;
        for (int i = 0; i < 12; ++i) chroma[(size_t) i] += c[(size_t) i] / sum;

        const double hop = 0.5 * size / rate;
        active += hop;
        const Key k = best();
        stable = (k.pc == last.pc && k.minor == last.minor) ? stable + hop : 0;
        last = k;
        // muestra la tonalidad en cuanto es estable; despues solo la cambia si la nueva es claramente mejor
        if (result.pc < 0) { if (active >= 2.5 && stable >= 2) result = k; }
        else if (stable >= 2 && score(k) > score(result) + 0.04) result = k;
        if (active >= 16) { if (result.pc < 0 || score(k) > score(result) + 0.01) result = k; done = true; }
    }
    static double score(const std::array<double, 12>& ch, Key k) {
        static const double maj[] = { 6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88 };
        static const double mn[]  = { 6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17 };
        const double* p = k.minor ? mn : maj;
        double mx = 0, my = 0, xy = 0, xx = 0, yy = 0;
        for (int i = 0; i < 12; ++i) { mx += ch[(size_t) i] / 12; my += p[i] / 12; }
        for (int i = 0; i < 12; ++i) {
            const double x = ch[(size_t) ((k.pc + i) % 12)] - mx, y = p[i] - my;
            xy += x * y; xx += x * x; yy += y * y;
        }
        return xy / std::sqrt(xx * yy + 1e-12);
    }
    double score(Key k) const { return score(chroma, k); }
    Key best() const { double margin; return best(chroma, margin); }
    static Key best(const std::array<double, 12>& ch, double& margin) {
        Key k; double top = -2, second = -2;
        for (int minor = 0; minor < 2; ++minor)
            for (int pc = 0; pc < 12; ++pc) {
                const double s = score(ch, { pc, minor == 1 });
                if (s > top) { second = top; top = s; k = { pc, minor == 1 }; }
                else if (s > second) second = s;
            }
        margin = top - second;
        return k;
    }

public:
    struct FileResult { Key key; bool doubtful = false; };

    // Analisis del archivo completo: ventana larga, corrige la afinacion y descarta ruido/percusion.
    static FileResult analyseFile(const std::vector<float>& x, double sr, const std::function<bool()>& stop) {
        const int n = sr > 50000 ? 32768 : 16384, hop = n / 4;
        struct Peak { double midi, weight; };
        std::vector<Peak> peaks;
        std::vector<std::complex<float>> a((size_t) n);
        std::vector<float> mag((size_t) n / 2);
        const int total = (int) x.size();
        for (int start = 0; start == 0 || start + n / 2 < total; start += hop) {
            if (stop()) return {};
            double energy = 0;
            for (int i = 0; i < n; ++i) {
                const float s = start + i < total ? x[(size_t) (start + i)] : 0.0f;
                energy += s * s;
                a[(size_t) i] = s * (0.5f - 0.5f * std::cos(6.2831853f * (float) i / (float) n));
            }
            if (std::sqrt(energy / n) < 0.002) continue;
            fft(a);
            for (int i = 0; i < n / 2; ++i) mag[(size_t) i] = std::abs(a[(size_t) i]);
            const int lo = std::max(2, (int) (55.0 * n / sr)), hi = std::min(n / 2 - 22, (int) (2000.0 * n / sr));
            const float top = *std::max_element(mag.begin() + lo, mag.begin() + hi);
            std::vector<Peak> found;
            double sum = 0;
            for (int i = lo; i <= hi; ++i) {
                const float m = mag[(size_t) i], l = mag[(size_t) i - 1], r = mag[(size_t) i + 1];
                if (m <= l || m < r || m < 0.03f * top) continue;
                float around = 0; int count = 0;
                for (int j = std::max(1, i - 20); j <= i + 20; ++j) { around += mag[(size_t) j]; ++count; }
                if (m < 3.0f * around / (float) count) continue;   // no es una nota clara
                const float d = l - 2 * m + r;
                const double f = (i + (d != 0 ? 0.5f * (l - r) / d : 0.0f)) * sr / n;
                found.push_back({ 69 + 12 * std::log2(f / 440.0), m });
                sum += m;
            }
            for (auto& p : found) peaks.push_back({ p.midi, p.weight / sum });
        }
        double re = 0, im = 0;
        for (auto& p : peaks) {
            const double ang = 6.283185307 * (p.midi - std::floor(p.midi));
            re += p.weight * std::cos(ang); im += p.weight * std::sin(ang);
        }
        const double offset = peaks.empty() ? 0.0 : std::atan2(im, re) / 6.283185307;   // en semitonos
        std::array<double, 12> ch {};
        for (auto& p : peaks) ch[(size_t) (((int) std::lround(p.midi - offset) % 12 + 12) % 12)] += p.weight;
        if (peaks.empty()) return {};
        FileResult r; double margin = 0;
        r.key = best(ch, margin);
        r.doubtful = margin < 0.05;
        return r;
    }

private:
    double rate = 44100, quiet = 0, active = 0, stable = 0;
    int size = 8192, fill = 0;
    std::vector<float> frame;
    std::array<double, 12> chroma {};
    Key last, result;
    bool done = false;
};
