#include "game/weapons/finisher_view.h"
#include "game/weapons/clip_pose.h"
#include "game/weapons/weapon_internal.h"
#include <algorithm>

namespace {
    constexpr const char* kAction = "finisher";

    // Ready in its own pace: whoever plays it only counts seconds.
    BotClip paced(FileReader& l, size_t bones, int bodies) {
        BotClip c = readClip(l, bones, bodies);
        if (const float pace = l.one<float>(); pace > 0) c.dur /= pace;
        return c;
    }
}

struct FinisherView::Data {
    std::vector<MaterialCpu> mat;
    std::vector<P<ID3D11ShaderResourceView>> tex;
    std::vector<Paint> pin;
    float hides = -1;
    bool turns = false, moves = false;
    BotClip body;
    struct Prop {
        Model model;
        Bone at;
        BotClip clip;
    };
    std::vector<Prop> props;
    WeaponEffects fx;
    SoundEvent sound;
    std::vector<std::vector<float>> curves;
};

bool FinisherView::init(Renderer& v, const std::filesystem::path& file, size_t bones, std::string& error) try {
    clear();
    auto o = std::make_shared<Data>();
    FileReader l = openLook(file, kVersion);
    ID3D11Device* d = v.dev();
    std::vector<TextureCpu> ts;
    std::vector<PaintCpu> pt;
    readMaterials(l, ts, o->mat);
    readPaints(l, pt, o->mat.size(), ts.size());
    if (l.text().empty()) return true;
    o->hides = l.one<float>();
    o->turns = l.one<int>() != 0;
    if ((o->moves = l.one<int>() != 0)) o->body = paced(l, bones, 2);
    for (size_t left = l.count(32); left > 0; left--) {
        Data::Prop& p = o->props.emplace_back();
        p.model = readModel(l, d, o->mat.size());
        l.copy(&p.at, sizeof(Bone));
        p.clip = paced(l, p.model.names.size(), 1);
    }
    o->fx.read(l, d, o->mat.size(), false);
    o->sound = readEvent(l);
    for (SoundVoice& s : o->sound.voices) {
        s.quieter = l.one<float>();
        s.louder = l.one<float>();
        l.copy(o->curves.emplace_back(41).data(), 164);
    }
    for (size_t i = 0; i < o->mat.size() && i < pt.size(); i++)
        if (!o->mat[i].mode && pt[i].exists) o->mat[i].mode = 3;
    smoothGradients(ts, pt);
    o->tex = createTextures(d, ts);
    o->pin = Paints::create(d, pt, o->tex);
    pi_.init(d);
    fx_.init(d);
    data_ = std::move(o);
    fx_.prepare(data_, data_->fx, data_->pin);
    return true;
} catch (const std::exception& e) {
    error = e.what();
    return false;
}

void FinisherView::clear() {
    fx_.clear();
    fx_.forget();
    data_.reset();
    on_ = false;
}

bool FinisherView::hasLooks() const { return data_ && (!data_->props.empty() || !data_->fx.places.empty()); }
const BotClip* FinisherView::clip() const { return data_ && data_->moves ? &data_->body : nullptr; }
float FinisherView::hides() const { return data_ ? data_->hides : -1; }
bool FinisherView::turns() const { return data_ && data_->turns; }

void FinisherView::begin(const Vec3& at, float yaw, Sound* sound, const SpikeView::Ear& ear) {
    if (!data_) return;
    on_ = true;
    t_ = 0;
    const float c = std::cos(yaw), s = std::sin(yaw);
    ground_ = {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, at.x, at.y, at.z, 1};
    fx_.clear();
    fx_.bind(data_, data_->fx, data_->pin, kAction, false, {});
    const Vec3 d = at - ear.at;
    if (sound && !data_->sound.voices.empty()) sound->playDistant(data_->sound, data_->curves, std::sqrt(dot(d, d)), ear.toward(at));
}

void FinisherView::end(Sound* sound) {
    if (!std::exchange(on_, false)) return;
    fx_.clear();
    if (sound) sound->stop(data_->sound);
}

void FinisherView::draw(Renderer& v, const SpikeView::Frame& f, const std::vector<std::string>& names, const std::vector<Matrix>& victim) {
    if (!data_ || (!on_ && fx_.isWarm())) return;
    ID3D11DeviceContext* x = v.ctx();
    SpikeView::frame(v, pi_, f, f.cam, 0);
    pi_.originals.mark = 0;
    if (!on_) return fx_.warm(x, pi_.originals);
    t_ += f.dt;
    std::vector<BoneMatrices> bones(data_->props.size());
    std::vector<Matrix> places;
    for (size_t k = 0; k < bones.size(); k++) {
        const Data::Prop& p = data_->props[k];
        places.push_back(matrix(p.at) * ground_);
        std::vector<Bone> pose = p.model.base;
        play(p.model, p.clip, t_, false, 1, pose);
        const std::vector<Matrix> g = placed(p.model, pose);
        for (size_t i = 0; i < g.size(); i++) bones[k][i] = p.model.inverse[i] * g[i] * places[k];
    }
    const auto draw = [&](bool translucent) {
        for (size_t k = 0; k < bones.size(); k++)
            pi_.draw(x, data_->props[k].model, bones[k], data_->mat, data_->tex, data_->pin, places[k], translucent);
    };
    draw(false);
    fx_.step(f.dt, 0, [&](const std::string& point, Matrix& at) {
        const auto& points = data_->fx.points;
        const auto p = std::find_if(points.begin(), points.end(), [&](const FxPoint& q) { return q.name == point; });
        const auto bone = std::find(names.begin(), names.end(), p == points.end() ? point : p->bone);
        const size_t i = size_t(bone - names.begin());
        at = i >= victim.size() ? ground_ : p == points.end() ? victim[i] : matrix(p->local) * victim[i];
        return true;
    }, eyeOf(f.cam));
    pi_.originals.scene(v.copyScene());
    ID3D11ShaderResourceView *z = nullptr, *mark = nullptr;
    v.copyDepth(z, mark);
    pi_.originals.depth(z, mark);
    draw(true);
    fx_.draw(v, pi_.originals, f.cam);
    pi_.originals.depth(nullptr, nullptr);
    pi_.originals.scene(nullptr);
}
