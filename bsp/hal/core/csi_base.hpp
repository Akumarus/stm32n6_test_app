#pragma once

template <class Derived>
class CsiBase {
  public:
    CsiBase() = default;
    ~CsiBase() = default;

    bool enableStream() { return self().enableStreamImpl(); }
    bool disableStream() { return self().disableStreamImpl(); }
    bool enableCapture() { return self().enableCaptureImpl(); }
    bool disableCapture() { return self().disableCaptureImpl(); }

  private:
    Derived &self() { return static_cast<Derived &>(*this); }
};
