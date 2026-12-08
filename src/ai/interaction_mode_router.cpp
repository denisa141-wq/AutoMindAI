#include "ai/interaction_mode_router.hpp"

#include <algorithm>
#include <initializer_list>
#include <string>

namespace automind::ai {
namespace {
std::string lowercase_utf8(std::string_view input) {
    std::string value(input);
    for (std::size_t i = 0; i + 1 < value.size(); ++i) {
        const auto lead = static_cast<unsigned char>(value[i]);
        const auto trail = static_cast<unsigned char>(value[i + 1]);
        if (lead == 0xD0 && trail >= 0x90 && trail <= 0x9F) {
            value[i + 1] = static_cast<char>(trail + 0x20); // А-П -> а-п
        } else if (lead == 0xD0 && trail >= 0xA0 && trail <= 0xAF) {
            value[i] = static_cast<char>(0xD1);
            value[i + 1] = static_cast<char>(trail - 0x20); // Р-Я -> р-я
        } else if (lead == 0xD0 && trail >= 0x80 && trail <= 0x8F) {
            value[i] = static_cast<char>(0xD1);
            value[i + 1] = static_cast<char>(trail + 0x10); // Ѐ-П with breve -> lowercase range
        } else if (lead == 0xD0 && trail == 0x81) {
            value[i] = static_cast<char>(0xD1);
            value[i + 1] = static_cast<char>(0x91); // Ё -> ё
        }
    }
    for (char& ch : value) {
        const auto c = static_cast<unsigned char>(ch);
        if (c >= 'A' && c <= 'Z') ch = static_cast<char>(c - 'A' + 'a');
    }
    return value;
}

bool contains_any(const std::string& text, std::initializer_list<std::string_view> terms) {
    return std::any_of(terms.begin(), terms.end(), [&](std::string_view term) {
        return text.find(term) != std::string::npos;
    });
}
} // namespace

InteractionMode InteractionModeRouter::update(std::string_view user_text) {
    const auto text = lowercase_utf8(user_text);

    const bool diagnostics = contains_any(text, {
        "диагност", "двигател", "эбу", "ecu", "obd", "ошибк", "датчик",
        "форсунк", "турбин", "коробк", "трансмисс", "давлен", "топлив",
        "винолс", "winols", "damos", "a2l", "прошив", "калибров", "автомобил",
        "p010", "p020", "p030", "p040", "p070", "p08"
    });
    const bool programming = contains_any(text, {
        "программир", "напиши код", "пиши код", "исправь код", "компиляц",
        "компилиру", "сборк", "cmake", "c++", "python", "функци", "класс ",
        "тест", "баг", "репозитор", "github", "интерфейс программы", "приложени"
    });
    const bool social = contains_any(text, {
        "привет", "здравствуй", "доброе утро", "добрый вечер", "как дела",
        "поговор", "поболта", "пообща", "скуч", "шут", "смешно", "флирт",
        "милая", "милый", "красивая", "красивый", "нравишься", "настроение",
        "устал", "отдох", "спасибо", "спокойной ночи", "доброй ночи",
        "как ты", "что нового", "расскажи о себе"
    });

    // Explicit technical intent always wins over social language in mixed messages.
    if (diagnostics) current_ = InteractionMode::Diagnostics;
    else if (programming) current_ = InteractionMode::Programming;
    else if (social) current_ = InteractionMode::Social;
    return current_;
}

InteractionMode InteractionModeRouter::current() const noexcept { return current_; }

void InteractionModeRouter::set_current(InteractionMode mode) noexcept { current_ = mode; }

std::string_view InteractionModeRouter::id(InteractionMode mode) noexcept {
    switch (mode) {
    case InteractionMode::Diagnostics: return "diagnostics";
    case InteractionMode::Programming: return "programming";
    case InteractionMode::Social: return "social";
    }
    return "diagnostics";
}

std::string_view InteractionModeRouter::system_instruction(InteractionMode mode) noexcept {
    switch (mode) {
    case InteractionMode::Diagnostics:
        return "Текущий режим: автомобильная диагностика. Будь точным техническим диагностом; отделяй факты, гипотезы и проверки.";
    case InteractionMode::Programming:
        return "Текущий режим: программирование AutoMindAI. Пиши проверяемый код, учитывай архитектуру проекта, объясняй изменения и тесты.";
    case InteractionMode::Social:
        return "Текущий режим: личное социальное общение. Поддерживай естественный дружеский разговор, уместный юмор и взаимный флирт, если собеседник сам задаёт такой тон. Не выдумывай эмоции или наблюдения.";
    }
    return {};
}

} // namespace automind::ai
