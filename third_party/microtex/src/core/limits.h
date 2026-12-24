#ifndef LIMITS_H_INCLUDED
#define LIMITS_H_INCLUDED

#include "utils/exceptions.h"

namespace tex {

/**
 * Bounds the work one formula can cause, which can grow exponentially with the
 * length of the source (nested macros, or a nested \middle: its content is laid
 * out twice). Added for zwriter, where the source can come from any document.
 */
class Limits {
private:
  inline static int _work = 0;

public:
  /** Call before each formula */
  static void reset() { _work = 0; }

  /** Count one step of parsing or layout */
  static void charge() {
    if (++_work > 50000) throw ex_parse("The equation is too complex");
  }
};

}  // namespace tex

#endif  // LIMITS_H_INCLUDED
