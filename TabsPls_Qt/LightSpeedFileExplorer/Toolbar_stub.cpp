#include <TabsPlsCore/Toolbar.hpp>

#include "ExplicitStub.hpp"

namespace TabsPlsPython::Toolbar {
bool operator==(const ToolbarItem& first, const ToolbarItem& second) {
    return first.id == second.id && first.displayName == second.displayName;
}

Toolbar::Toolbar(std::string id, std::vector<ToolbarItem> items) : m_id(std::move(id)), m_items(std::move(items)) {}

const std::string& Toolbar::GetId() const { return m_id; }

const std::vector<ToolbarItem>& Toolbar::GetItems() const { return m_items; }

bool operator==(const Toolbar& first, const Toolbar& second) {
    return first.m_id == second.m_id && first.m_items == second.m_items;
}

bool ComponentIsAvailable() { return false; }

void Init() { throw ExplicitStubException(); }

std::vector<Toolbar> LoadToolbars(const FileSystem::Directory&) { throw ExplicitStubException(); }

ActivationResult Activate(const Toolbar&, const ToolbarItem&, ActivationMethod, const Activator*) {
    throw ExplicitStubException();
}
} // namespace TabsPlsPython::Toolbar
