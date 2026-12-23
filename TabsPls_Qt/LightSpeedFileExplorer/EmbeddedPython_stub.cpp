#include <TabsPlsCore/EmbeddedPython.hpp>
#include <TabsPls_Python/TabsPls_Python.hpp>

#include "ExplicitStub.hpp"

namespace TabsPlsPython {
void Init(const char*) { throw ExplicitStubException(); }
} // namespace TabsPlsPython

namespace TabsPlsPython::EmbeddedPython {
bool ComponentIsAvailable() { return false; }

void Init(const char*) { throw ExplicitStubException(); }
} // namespace TabsPlsPython::EmbeddedPython
