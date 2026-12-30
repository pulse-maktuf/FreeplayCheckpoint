#include <cassert>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <iostream>
struct Vector {float X=0,Y=0,Z=0;};
#include "DodgeCheckpointStore.h"
struct FakeGameState {
    std::uint32_t pos = 0, velocity = 0;
    void write(std::ostream& out) const {
        out.write(reinterpret_cast<const char*>(&pos), 4);
        out.write(reinterpret_cast<const char*>(&velocity), 4);
    }
};
static DodgeHistoryState makeDodge(float t) {
    DodgeHistoryState d{};
    d.valid = true; d.active = true; d.activityTime = t;
    d.direction = {0.25f,-0.5f,0.75f}; d.torque={1.0f,2.0f,-3.0f};
    d.airControlValid = true; d.airControlDisableTimeRemaining = 0.1f;
    d.flipComponentValid = true; d.flipComponentActive = true;
    d.flipComponentActivityTime = t / 2;
    return d;
}
int main() {
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / "fpc_dodge_sidecar_test_20261014";
    fs::remove_all(root); fs::create_directories(root);
    const auto file = root / "old.data";
    // Sidecar writes must never alter the original v1 .data bytes.
    const std::string legacyBytes = "original-v1-file-with-fixed-size-records";
    { std::ofstream out(file, std::ios::binary); out << legacyBytes; }
    auto originalUnchanged = [&]() {
        std::ifstream in(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()) == legacyBytes;
    };
    std::vector<FakeGameState> states{{111,333},{222,444},{555,666}};
    std::vector<DodgeHistoryState> meta;
    assert(!DodgeCheckpointStore::Load(file, states, meta));
    assert(meta.size()==3 && !meta[0].valid && !meta[1].valid);
    assert(DodgeCheckpointStore::Save(file, states, meta));
    assert(!fs::exists(DodgeCheckpointStore::SidecarPath(file)));
    meta[0]=makeDodge(.35f); meta[2]=makeDodge(.72f);
    assert(DodgeCheckpointStore::Save(file, states, meta));
    assert(originalUnchanged());
    std::vector<DodgeHistoryState> read;
    assert(DodgeCheckpointStore::Load(file, states, read));
    assert(read[0].valid && !read[1].valid && read[2].valid);
    assert(read[0].activityTime==.35f && read[2].activityTime==.72f);
    assert(read[2].direction.Y==-0.5f && read[2].flipComponentActive);
    auto altered=states; altered[0].velocity++;
    assert(DodgeCheckpointStore::Load(file, altered, read));
    assert(!read[0].valid && read[2].valid);
    // Legacy plugin reorders/deletes checkpoints: count mismatch -> ignore all.
    altered.pop_back();
    assert(!DodgeCheckpointStore::Load(file, altered, read));
    assert(read.size()==2 && !read[0].valid && !read[1].valid);
    // Existing valid sidecar must be overwritten with new contents.
    assert(DodgeCheckpointStore::Save(file, states, meta));
    assert(DodgeCheckpointStore::Save(file, states, meta));
    assert(DodgeCheckpointStore::Load(file, states, read));
    // File may be moved with the preset.
    auto cloned = root/"clone.dodge";
    fs::copy_file(DodgeCheckpointStore::SidecarPath(file), cloned);
    assert(DodgeCheckpointStore::Load(root/"clone.data", states, read));
    // Truncated metadata should not produce partially valid results.
    fs::resize_file(cloned, 15);
    assert(!DodgeCheckpointStore::Load(root/"clone.data", states, read));
    assert(read.size()==3 && !read[0].valid);
    // Unsupported extension version ignored.
    {
        auto p=DodgeCheckpointStore::SidecarPath(file);
        std::fstream io(p, std::ios::binary|std::ios::in|std::ios::out);
        io.seekp(8); io.put('\x02');
    }
    assert(!DodgeCheckpointStore::Load(file, states, read));
    // NaN metadata must never be written.
    meta[1]=makeDodge(1);
    meta[1].torque.Z=std::nanf("");
    assert(!DodgeCheckpointStore::Save(file, states, meta));
    // The flip in the text of a copied shot.
    {
        const auto flip = makeDodge(.35f);
        const std::string text = "QUJD" + DodgeCheckpointStore::ToText(flip);
        const auto got = DodgeCheckpointStore::FromText(text);
        assert(got.valid && got.active && got.activityTime==.35f && got.direction.Y==-0.5f && got.torque.Z==-3.0f);
        assert(got.airControlValid && got.flipComponentActive && got.flipComponentActivityTime==flip.flipComponentActivityTime);
        assert(text.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/") == 4);
        assert(DodgeCheckpointStore::ToText({}).empty() && !DodgeCheckpointStore::FromText("QUJD").valid);
        for (std::size_t cut = 0; cut < text.size(); ++cut) assert(!DodgeCheckpointStore::FromText(text.substr(0, cut)).valid);
        assert(!DodgeCheckpointStore::FromText(text + "00").valid && !DodgeCheckpointStore::FromText("QUJD-2" + text.substr(6)).valid);
        auto bad = text; bad[20] = 'x';
        assert(!DodgeCheckpointStore::FromText(bad).valid);
    }
    // No metadata after deletion must remove stale sidecar.
    meta.assign(3,{});
    assert(DodgeCheckpointStore::Save(file, states, meta));
    assert(!fs::exists(DodgeCheckpointStore::SidecarPath(file)));
    fs::remove_all(root);
    std::cout<<"sidecar compatibility tests passed\n";
}
