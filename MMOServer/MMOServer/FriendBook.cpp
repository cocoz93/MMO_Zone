#include "FriendBook.h"

#include <cstring>

const FriendRow* CFriendBook::FindId(CharacterId id) const
{
    for (const FriendRow& r : _rows)
    {
        if (r.id == id)
            return &r;
    }
    return nullptr;
}

const FriendRow* CFriendBook::FindName(const char16_t (&name)[CHAR_NAME_MAX_LEN]) const
{
    for (const FriendRow& r : _rows)
    {
        if (std::memcmp(r.name, name, sizeof(r.name)) == 0)
            return &r;
    }
    return nullptr;
}

bool CFriendBook::Add(CharacterId id, const char16_t (&name)[CHAR_NAME_MAX_LEN])
{
    if (FindId(id) != nullptr)
        return false;
    FriendRow row;
    row.id = id;
    std::memcpy(row.name, name, sizeof(row.name));
    row.online = false;
    _rows.push_back(row);
    return true;
}

bool CFriendBook::Remove(CharacterId id, FriendRow& out)
{
    for (auto it = _rows.begin(); it != _rows.end(); ++it)
    {
        if (it->id != id)
            continue;
        out = *it;
        out.online = false;
        _rows.erase(it);
        return true;
    }
    return false;
}

bool CFriendBook::SetOnline(CharacterId id, bool online, bool& changed)
{
    changed = false;
    for (FriendRow& r : _rows)
    {
        if (r.id != id)
            continue;
        changed = (r.online != online);
        r.online = online;
        return true;
    }
    return false;
}

void CFriendBook::ClearOnline()
{
    for (FriendRow& r : _rows)
        r.online = false;
}

void CFriendBook::Ids(std::vector<int64_t>& out) const
{
    out.clear();
    for (const FriendRow& r : _rows)
        out.push_back(ToInt(r.id));
}
