#pragma once

static const wchar_t* audio_caption() {
    static const wchar_t* const choose[] = {
        L"Voces EN/ES (opcional). Elige la carpeta «main» del otro idioma.",
        L"EN/ES voices (optional). Select the other language’s “main” folder.",
        L"Vozes EN/ES (opcional). Selecione a pasta “main” do outro idioma.",
        L"Voix EN/ES (facultatif). Choisissez le dossier « main » de l’autre langue.",
        L"Sprachausgabe EN/ES (optional). Ordner „main“ der anderen Sprache auswählen.",
        L"Voci EN/ES (facoltativo). Seleziona la cartella «main» dell’altra lingua.",
        L"Озвучка EN/ES (необязательно). Выберите папку «main» другого языка.",
        L"Głosy EN/ES (opcjonalnie). Wybierz folder „main” drugiego języka.",
        L"EN/ES sesleri (isteğe bağlı). Diğer dilin “main” klasörünü seçin.",
        L"英語・スペイン語の音声（任意）。もう一方の言語の「main」フォルダーを選択します。",
        L"영어 및 스페인어 음성(선택 사항). 다른 언어의 ‘main’ 폴더를 선택하세요.",
        L"英语和西班牙语配音（可选）。请选择另一种语言的“main”文件夹。"
    };
    static const wchar_t* const included[] = {
        L"Voces en inglés y español incluidas. Textos en 14 variantes.",
        L"English and Spanish voices included. Text in 14 language variants.",
        L"Vozes em inglês e espanhol incluídas. Texto em 14 variantes.",
        L"Voix anglaises et espagnoles incluses. Textes en 14 variantes.",
        L"Englische und spanische Sprachausgabe enthalten. Texte in 14 Varianten.",
        L"Voci in inglese e spagnolo incluse. Testi in 14 varianti.",
        L"Включена озвучка на английском и испанском. 14 вариантов текста.",
        L"Dołączono głosy angielskie i hiszpańskie. 14 wersji językowych tekstu.",
        L"İngilizce ve İspanyolca sesler dahil. Metinler 14 dil seçeneğiyle sunulur.",
        L"英語・スペイン語の音声を収録。テキストは14種類から選べます。",
        L"영어 및 스페인어 음성이 포함되어 있습니다. 텍스트는 14가지로 제공됩니다.",
        L"包含英语和西班牙语配音。提供 14 种文本语言选项。"
    };
    static_assert(sizeof(choose)/sizeof(*choose)==LANG_COUNT && sizeof(included)==sizeof(choose));
    return (has_volume ? included : choose)[g_app.lang_idx];
}
