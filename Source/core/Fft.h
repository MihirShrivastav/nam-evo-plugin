#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace namevo::core
{
// Self-contained, allocation-free-at-runtime radix-2 Cooley-Tukey complex FFT.
// Precomputes bit-reversal table and twiddle factors in prepare(size).
class Radix2Fft
{
public:
  struct Complex
  {
    float re = 0.0f;
    float im = 0.0f;
  };

  void prepare(int size)
  {
    // Round up to power of two >= 2.
    int n = 2;
    while (n < size)
      n <<= 1;
    n_ = n;
    inv_n_ = 1.0f / static_cast<float>(n_);

    bitrev_.resize(static_cast<std::size_t>(n_));
    int log2n = 0;
    for (int t = n_; t > 1; t >>= 1)
      ++log2n;

    for (int i = 0; i < n_; ++i)
    {
      int rev = 0;
      int x = i;
      for (int b = 0; b < log2n; ++b)
      {
        rev = (rev << 1) | (x & 1);
        x >>= 1;
      }
      bitrev_[static_cast<std::size_t>(i)] = rev;
    }

    // Precompute half-circle twiddles for forward FFT: exp(-j * 2*pi*k / N)
    twiddle_.resize(static_cast<std::size_t>(n_ / 2));
    constexpr double kTwoPi = 6.28318530717958647692;
    for (int k = 0; k < n_ / 2; ++k)
    {
      const double angle = -kTwoPi * static_cast<double>(k) / static_cast<double>(n_);
      twiddle_[static_cast<std::size_t>(k)] = {
        static_cast<float>(std::cos(angle)),
        static_cast<float>(std::sin(angle))
      };
    }
  }

  [[nodiscard]] int size() const noexcept { return n_; }

  // In-place forward complex FFT (no scaling).
  void forward(Complex* data) const noexcept
  {
    transform(data, false);
  }

  // In-place inverse complex FFT (scaled by 1/N).
  void inverse(Complex* data) const noexcept
  {
    transform(data, true);
    for (int i = 0; i < n_; ++i)
    {
      data[i].re *= inv_n_;
      data[i].im *= inv_n_;
    }
  }

  // Convenience: real input of length n_ -> complex spectrum of length n_.
  void forward_real(const float* real_in, Complex* spec_out) const noexcept
  {
    for (int i = 0; i < n_; ++i)
      spec_out[i] = {real_in[i], 0.0f};
    forward(spec_out);
  }

private:
  void transform(Complex* data, bool invert) const noexcept
  {
    for (int i = 0; i < n_; ++i)
    {
      const int j = bitrev_[static_cast<std::size_t>(i)];
      if (i < j)
        std::swap(data[i], data[j]);
    }

    for (int len = 2; len <= n_; len <<= 1)
    {
      const int half = len >> 1;
      const int stride = n_ / len;
      for (int i = 0; i < n_; i += len)
      {
        int tw_idx = 0;
        for (int j = 0; j < half; ++j)
        {
          Complex w = twiddle_[static_cast<std::size_t>(tw_idx)];
          if (invert)
            w.im = -w.im;
          tw_idx += stride;

          const Complex u = data[i + j];
          const Complex v = data[i + j + half];
          const float tr = v.re * w.re - v.im * w.im;
          const float ti = v.re * w.im + v.im * w.re;

          data[i + j] = {u.re + tr, u.im + ti};
          data[i + j + half] = {u.re - tr, u.im - ti};
        }
      }
    }
  }

  int n_ = 0;
  float inv_n_ = 0.0f;
  std::vector<int> bitrev_;
  std::vector<Complex> twiddle_;
};
} // namespace namevo::core
