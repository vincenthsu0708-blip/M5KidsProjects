#!/usr/bin/env python3
"""Generate vocab_grade5.json (10 units x 16 words = 160 words) and src/vocab_builtin.h."""

from __future__ import annotations

import json
import re
from pathlib import Path

PROJECT_DIR = Path(__file__).resolve().parent.parent
DATA_DIR = PROJECT_DIR / "data"
SRC_DIR = PROJECT_DIR / "src"

UNITS = [
    {
        "id": "u01",
        "title_zh": "星期與時間",
        "title_en": "Days & Time",
        "color": "0x2563EB",
        "words": [
            ("Sunday", "n.", "星期日", "We go to the park on Sunday.", "我們星期日去公園。"),
            ("Monday", "n.", "星期一", "I have math class on Monday.", "我星期一有數學課。"),
            ("Tuesday", "n.", "星期二", "Tuesday comes after Monday.", "星期二在星期一之後。"),
            ("Wednesday", "n.", "星期三", "We have art class on Wednesday.", "我們星期三有美術課。"),
            ("Thursday", "n.", "星期四", "Is today Thursday or Friday?", "今天是星期四還是星期五？"),
            ("Friday", "n.", "星期五", "I feel happy on Friday night.", "我星期五晚上很開心。"),
            ("Saturday", "n.", "星期六", "Let's play basketball on Saturday.", "我們星期六去打籃球吧。"),
            ("today", "n.", "今天", "What day is today?", "今天星期幾？"),
            ("tomorrow", "n.", "明天", "We have an English test tomorrow.", "我們明天有英文考試。"),
            ("yesterday", "n.", "昨天", "It was sunny yesterday.", "昨天是晴天。"),
            ("morning", "n.", "早上", "I drink milk every morning.", "我每天早上喝牛奶。"),
            ("afternoon", "n.", "下午", "She reads books in the afternoon.", "她下午看書。"),
            ("evening", "n.", "傍晚", "We eat dinner in the evening.", "我們在傍晚吃晚餐。"),
            ("night", "n.", "夜晚", "Good night and sleep well.", "晚安，祝你好夢。"),
            ("weekend", "n.", "週末", "I visit Grandma on the weekend.", "我週末去拜訪奶奶。"),
            ("o'clock", "adv.", "……點鐘", "It is seven o'clock now.", "現在是七點鐘。"),
        ],
    },
    {
        "id": "u02",
        "title_zh": "學校與科目",
        "title_en": "School & Subjects",
        "color": "0x0D9488",
        "words": [
            ("English", "n.", "英文", "English is my favorite subject.", "英文是我最喜歡的科目。"),
            ("math", "n.", "數學", "He is good at math.", "他很擅長數學。"),
            ("science", "n.", "自然", "We do fun tests in science class.", "我們在自然課做有趣的實驗。"),
            ("art", "n.", "美術", "I like to draw in art class.", "我喜歡在美術課畫畫。"),
            ("music", "n.", "音樂", "We sing songs in music class.", "我們在音樂課唱歌。"),
            ("PE", "n.", "體育", "We run and jump in PE class.", "我們在體育課跑步和跳躍。"),
            ("Chinese", "n.", "國語", "We read stories in Chinese class.", "我們在國語課讀故事。"),
            ("class", "n.", "課堂；班級", "Our class starts at eight.", "我們的課八點開始。"),
            ("homework", "n.", "回家作業", "Please finish your homework first.", "請先完成你的回家作業。"),
            ("test", "n.", "考試", "I studied hard for the test.", "我為了考試努力讀書。"),
            ("library", "n.", "圖書館", "Be quiet in the library.", "在圖書館請保持安靜。"),
            ("gym", "n.", "體育館", "They play volleyball in the gym.", "他們在體育館打排球。"),
            ("playground", "n.", "操場", "Kids run on the playground.", "小朋友在操場上跑步。"),
            ("classroom", "n.", "教室", "Keep our classroom clean.", "保持我們的教室乾淨。"),
            ("student", "n.", "學生", "She is a fifth grade student.", "她是一位五年級的學生。"),
            ("teacher", "n.", "老師", "Our teacher is very kind.", "我們的老師非常親切。"),
        ],
    },
    {
        "id": "u03",
        "title_zh": "國家與旅遊",
        "title_en": "Countries & Travel",
        "color": "0x7C3AED",
        "words": [
            ("Taiwan", "n.", "台灣", "I live in Taiwan.", "我住在台灣。"),
            ("Japan", "n.", "日本", "We want to visit Japan next year.", "我們明年想去日本玩。"),
            ("Korea", "n.", "韓國", "My sister likes music from Korea.", "我姊姊喜歡韓國的音樂。"),
            ("America", "n.", "美國", "My uncle works in America.", "我叔叔在美國工作。"),
            ("Canada", "n.", "加拿大", "It snows a lot in Canada.", "加拿大常下大雪。"),
            ("England", "n.", "英國", "People speak English in England.", "英國人說英文。"),
            ("Australia", "n.", "澳洲", "Koalas live in Australia.", "無尾熊住在澳洲。"),
            ("France", "n.", "法國", "Paris is a famous city in France.", "巴黎是法國著名的城市。"),
            ("country", "n.", "國家", "Which country do you want to visit?", "你想去哪個國家玩？"),
            ("city", "n.", "城市", "Taipei is a busy city.", "台北是一座熱鬧的城市。"),
            ("world", "n.", "世界", "There are many countries in the world.", "世界上有許多國家。"),
            ("flag", "n.", "國旗", "Look at the red and blue flag.", "看那面紅色和藍色的國旗。"),
            ("trip", "n.", "旅行", "Have a nice trip!", "祝你旅途愉快！"),
            ("map", "n.", "地圖", "Let's check the map first.", "我們先看一下地圖。"),
            ("ticket", "n.", "車票；門票", "Do you have your train ticket?", "你有帶你的火車票嗎？"),
            ("camera", "n.", "相機", "Take a photo with your camera.", "用你的相機拍張照吧。"),
        ],
    },
    {
        "id": "u04",
        "title_zh": "季節與天氣",
        "title_en": "Seasons & Weather",
        "color": "0xEA580C",
        "words": [
            ("spring", "n.", "春天", "Flowers bloom in spring.", "花朵在春天盛開。"),
            ("summer", "n.", "夏天", "I love swimming in summer.", "我喜歡在夏天游泳。"),
            ("fall", "n.", "秋天", "The leaves turn yellow in fall.", "樹葉在秋天變黃。"),
            ("winter", "n.", "冬天", "It is very cold in winter.", "冬天非常寒冷。"),
            ("sunny", "adj.", "晴朗的", "It is a bright sunny day.", "今天是陽光普照的好天氣。"),
            ("rainy", "adj.", "下雨的", "Stay inside on a rainy day.", "下雨天待在室內吧。"),
            ("cloudy", "adj.", "多雲的", "The sky is cloudy today.", "今天天空多雲。"),
            ("windy", "adj.", "起風的", "It is too windy to fly a kite.", "風太大了不能放風箏。"),
            ("snowy", "adj.", "下雪的", "We make a snowman on snowy days.", "我們在下雪天堆雪人。"),
            ("warm", "adj.", "溫暖的", "Spring is warm and nice.", "春天溫暖又舒適。"),
            ("cool", "adj.", "涼爽的", "The wind feels cool in fall.", "秋天的風吹起來很涼爽。"),
            ("hot", "adj.", "炎熱的", "Summer is very hot in Taiwan.", "台灣的夏天非常炎熱。"),
            ("cold", "adj.", "寒冷的", "Put on your coat when it is cold.", "天冷時要穿上外套。"),
            ("weather", "n.", "天氣", "How is the weather today?", "今天的天氣如何？"),
            ("umbrella", "n.", "雨傘", "Take an umbrella with you.", "記得帶一把雨傘。"),
            ("rainbow", "n.", "彩虹", "Look at the rainbow after the rain.", "看雨後的彩虹！"),
        ],
    },
    {
        "id": "u05",
        "title_zh": "作息與動作",
        "title_en": "Daily Actions",
        "color": "0x0284C7",
        "words": [
            ("wake up", "phr.", "醒來", "I wake up at six thirty.", "我六點半醒來。"),
            ("get up", "phr.", "起床", "Time to get up for school!", "該起床上學囉！"),
            ("brush", "v.", "刷", "I brush my teeth every night.", "我每天晚上刷牙。"),
            ("wash", "v.", "洗", "Wash your hands before eating.", "吃飯前要洗手。"),
            ("study", "v.", "讀書；學習", "I study English after dinner.", "我晚餐後讀英文。"),
            ("read", "v.", "閱讀", "I like to read comic books.", "我喜歡看漫畫書。"),
            ("write", "v.", "寫", "Please write your name here.", "請把你的名字寫在這裡。"),
            ("draw", "v.", "畫畫", "Can you draw a cute cat?", "你會畫一隻可愛的貓嗎？"),
            ("sing", "v.", "唱歌", "She can sing very well.", "她唱歌非常好聽。"),
            ("dance", "v.", "跳舞", "They dance to the music.", "他們隨著音樂跳舞。"),
            ("swim", "v.", "游泳", "We swim in the pool.", "我們在泳池游泳。"),
            ("cook", "v.", "煮飯", "Dad likes to cook soup.", "爸爸喜歡煮湯。"),
            ("exercise", "v.", "運動", "We exercise every morning.", "我們每天早上運動。"),
            ("play", "v.", "玩；演奏", "Let's play a fun game.", "我們來玩有趣的遊戲吧。"),
            ("listen", "v.", "聽", "Listen to the teacher carefully.", "專心聽老師說話。"),
            ("speak", "v.", "說", "Can you speak English?", "你會說英文嗎？"),
        ],
    },
    {
        "id": "u06",
        "title_zh": "食物與三餐",
        "title_en": "Food & Meals",
        "color": "0xD97706",
        "words": [
            ("breakfast", "n.", "早餐", "I eat eggs for breakfast.", "我早餐吃蛋。"),
            ("lunch", "n.", "午餐", "What is for lunch today?", "今天午餐吃什麼？"),
            ("dinner", "n.", "晚餐", "My family eats dinner together.", "我們全家一起吃晚餐。"),
            ("rice", "n.", "米飯", "I want a bowl of rice.", "我想要一碗飯。"),
            ("noodles", "n.", "麵條", "Beef noodles are delicious.", "牛肉麵很好吃。"),
            ("bread", "n.", "麵包", "She eats bread with butter.", "她吃塗奶油的麵包。"),
            ("soup", "n.", "湯", "This corn soup is hot.", "這碗玉米濃湯很燙。"),
            ("salad", "n.", "沙拉", "Eating salad is healthy.", "吃沙拉很健康。"),
            ("sandwich", "n.", "三明治", "I made a ham sandwich.", "我做了一個火腿三明治。"),
            ("chicken", "n.", "雞肉", "We had fried chicken for dinner.", "我們晚餐吃了炸雞。"),
            ("fish", "n.", "魚肉", "My cat loves to eat fish.", "我的貓喜歡吃魚。"),
            ("egg", "n.", "蛋", "He eats one egg every day.", "他每天吃一顆蛋。"),
            ("fruit", "n.", "水果", "Taiwan has sweet fruit.", "台灣有很甜的水果。"),
            ("vegetable", "n.", "蔬菜", "Eat more green vegetable.", "多吃綠色蔬菜。"),
            ("juice", "n.", "果汁", "May I have some orange juice?", "我可以喝一點柳橙汁嗎？"),
            ("milk", "n.", "牛奶", "Drink milk to grow tall.", "喝牛奶長高高。"),
        ],
    },
    {
        "id": "u07",
        "title_zh": "地點與社區",
        "title_en": "Places & Town",
        "color": "0x16A34A",
        "words": [
            ("school", "n.", "學校", "I walk to school with my friend.", "我和朋友走路去學校。"),
            ("home", "n.", "家", "Let's go home now.", "我們現在回家吧。"),
            ("park", "n.", "公園", "We ride bikes in the park.", "我們在公園騎腳踏車。"),
            ("zoo", "n.", "動物園", "We saw lions at the zoo.", "我們在動物園看到獅子。"),
            ("hospital", "n.", "醫院", "Doctors work in a hospital.", "醫生在醫院工作。"),
            ("bank", "n.", "銀行", "Mom goes to the bank.", "媽媽去銀行辦事。"),
            ("post office", "n.", "郵局", "Send this letter at the post office.", "去郵局寄這封信。"),
            ("supermarket", "n.", "超市", "We buy milk at the supermarket.", "我們在超市買牛奶。"),
            ("restaurant", "n.", "餐廳", "This restaurant has great pasta.", "這家餐廳的義大利麵很棒。"),
            ("bookstore", "n.", "書店", "I bought a storybook at the bookstore.", "我在書店買了一本故事書。"),
            ("museum", "n.", "博物館", "We saw dinosaur bones at the museum.", "我們在博物館看到恐龍骨頭。"),
            ("station", "n.", "車站", "Meet me at the train station.", "在火車站和我碰面。"),
            ("movie theater", "n.", "電影院", "We watch cartoons at the movie theater.", "我們在電影院看卡通。"),
            ("beach", "n.", "海灘", "Kids build sandcastles on the beach.", "小朋友在海灘堆沙堡。"),
            ("mountain", "n.", "山", "Let's climb the mountain this Sunday.", "這週日我們去爬山吧。"),
            ("street", "n.", "街道", "Look both ways before crossing the street.", "過馬路前要看左右兩邊。"),
        ],
    },
    {
        "id": "u08",
        "title_zh": "交通與方向",
        "title_en": "Transport & Way",
        "color": "0x4F46E5",
        "words": [
            ("bus", "n.", "公車", "I take the bus to school.", "我搭公車去上學。"),
            ("car", "n.", "汽車", "Dad drives his car to work.", "爸爸開車去上班。"),
            ("bike", "n.", "腳踏車", "Can you ride a bike?", "你會騎腳踏車嗎？"),
            ("scooter", "n.", "機車", "Wear a helmet on a scooter.", "騎機車要戴安全帽。"),
            ("MRT", "n.", "捷運", "The MRT is fast and clean.", "捷運又快又乾淨。"),
            ("train", "n.", "火車", "We take the train to Tainan.", "我們搭火車去台南。"),
            ("plane", "n.", "飛機", "The plane flies high in the sky.", "飛機在高空中飛翔。"),
            ("boat", "n.", "小船", "We row a boat on the lake.", "我們在湖上划船。"),
            ("taxi", "n.", "計程車", "Let's take a taxi home.", "我們搭計程車回家吧。"),
            ("on foot", "phr.", "走路", "She goes to the park on foot.", "她走路去公園。"),
            ("left", "n.", "左邊", "Turn left at the corner.", "在轉角向左轉。"),
            ("right", "n.", "右邊", "The bookstore is on your right.", "書店在你的右邊。"),
            ("straight", "adv.", "直走", "Go straight for two blocks.", "直走兩個街口。"),
            ("turn", "v.", "轉彎", "Turn right after the bank.", "過了銀行向右轉。"),
            ("near", "prep.", "在……附近", "My school is near my home.", "我的學校在我家附近。"),
            ("far", "adj.", "遠的", "The zoo is far from here.", "動物園離這裡很遠。"),
        ],
    },
    {
        "id": "u09",
        "title_zh": "情緒與健康",
        "title_en": "Feelings & Health",
        "color": "0xE11D48",
        "words": [
            ("happy", "adj.", "開心的", "I am so happy today!", "我今天好開心！"),
            ("sad", "adj.", "難過的", "Don't be sad, I am here.", "別難過，我在這裡。"),
            ("angry", "adj.", "生氣的", "Take a deep breath when you feel angry.", "生氣時深呼吸一下。"),
            ("tired", "adj.", "累的", "I am tired after running.", "跑完步我好累。"),
            ("excited", "adj.", "興奮的", "We are excited about the trip.", "我們對這趟旅行很興奮。"),
            ("nervous", "adj.", "緊張的", "He feels nervous before the test.", "他考試前覺得很緊張。"),
            ("hungry", "adj.", "餓的", "I am hungry, let's eat!", "我餓了，我們吃飯吧！"),
            ("thirsty", "adj.", "口渴的", "Drink water when you are thirsty.", "口渴的時候要喝水。"),
            ("sick", "adj.", "生病的", "She is sick and stays in bed.", "她生病了，待在床上休息。"),
            ("headache", "n.", "頭痛", "I have a bad headache.", "我頭痛得很厲害。"),
            ("fever", "n.", "發燒", "He has a high fever today.", "他今天發高燒。"),
            ("cough", "n.", "咳嗽", "Cover your mouth when you cough.", "咳嗽時要遮住嘴巴。"),
            ("toothache", "n.", "牙痛", "Brush well or you get a toothache.", "好好刷牙不然會牙痛。"),
            ("stomachache", "n.", "肚子痛", "Too much candy gives you a stomachache.", "吃太多糖果會肚子痛。"),
            ("rest", "v.", "休息", "You should rest at home.", "你應該在家休息。"),
            ("medicine", "n.", "藥", "Take your medicine after meals.", "飯後要記得吃藥。"),
        ],
    },
    {
        "id": "u10",
        "title_zh": "職業與衣物",
        "title_en": "Jobs & Clothes",
        "color": "0x0891B2",
        "words": [
            ("doctor", "n.", "醫生", "The doctor helps sick people.", "醫生幫助生病的人。"),
            ("nurse", "n.", "護理師", "The nurse is very gentle.", "護理師非常溫柔。"),
            ("police officer", "n.", "警察", "The police officer keeps us safe.", "警察保護我們的安全。"),
            ("firefighter", "n.", "消防員", "A firefighter is very brave.", "消防員非常勇敢。"),
            ("farmer", "n.", "農夫", "The farmer grows fresh rice.", "農夫種植新鮮的稻米。"),
            ("chef", "n.", "廚師", "The chef cooks yummy food.", "廚師煮美味的食物。"),
            ("driver", "n.", "司機", "Say thank you to the bus driver.", "對公車司機說謝謝。"),
            ("singer", "n.", "歌手", "She wants to be a singer.", "她想成為一名歌手。"),
            ("shirt", "n.", "襯衫", "He wears a clean white shirt.", "他穿著乾淨的白襯衫。"),
            ("jacket", "n.", "外套", "Put on your blue jacket.", "穿上你的藍色外套。"),
            ("sweater", "n.", "毛衣", "This red sweater is very warm.", "這件紅毛衣很保暖。"),
            ("dress", "n.", "洋裝", "She wears a pretty pink dress.", "她穿著漂亮的粉紅洋裝。"),
            ("pants", "n.", "長褲", "My school pants are dark blue.", "我的學校長褲是深藍色的。"),
            ("shorts", "n.", "短褲", "I wear shorts in summer.", "我夏天穿短褲。"),
            ("shoes", "n.", "鞋子", "Tie your shoes before running.", "跑步前要綁好鞋帶。"),
            ("socks", "n.", "襪子", "Where are my white socks?", "我的白襪子在哪裡？"),
        ],
    },
]


def make_cloze(sentence: str, word: str) -> str:
    pattern = re.compile(r"\b" + re.escape(word) + r"\b", re.IGNORECASE)
    replaced, count = pattern.subn("______", sentence, count=1)
    if count != 1:
        raise ValueError(f"Could not find exact word {word!r} in sentence {sentence!r}")
    return replaced


def c_escape(s: str) -> str:
    return (
        s.replace("\\", "\\\\")
        .replace('"', '\\"')
        .replace("\n", "\\n")
    )


def main() -> None:
    DATA_DIR.mkdir(parents=True, exist_ok=True)
    SRC_DIR.mkdir(parents=True, exist_ok=True)

    json_units = []
    flat_words = []

    for u_idx, u in enumerate(UNITS):
        unit_words = []
        for w_idx, (word, pos, zh, sentence, sentence_zh) in enumerate(u["words"]):
            wid = f"{u['id']}_{w_idx + 1:02d}"
            cloze = make_cloze(sentence, word)
            entry = {
                "id": wid,
                "unit_index": u_idx,
                "word": word,
                "pos": pos,
                "zh": zh,
                "sentence": sentence,
                "cloze": cloze,
                "sentence_zh": sentence_zh,
            }
            unit_words.append(entry)
            flat_words.append(entry)

        json_units.append(
            {
                "id": u["id"],
                "title_zh": u["title_zh"],
                "title_en": u["title_en"],
                "color": u["color"],
                "words": unit_words,
            }
        )

    payload = {
        "schema_version": 1,
        "grade": "Taiwan MOE Grade 5 (Cross-Publisher Core 160)",
        "unit_count": len(json_units),
        "word_count": len(flat_words),
        "units": json_units,
    }

    json_path = DATA_DIR / "vocab_grade5.json"
    json_path.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    # Emit C++ header
    lines = [
        "#pragma once",
        "// Auto-generated by scripts/build_vocab_data.py — do not edit manually.",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace trainer {",
        "",
        "struct BuiltinUnit {",
        "  const char* id;",
        "  const char* title_zh;",
        "  const char* title_en;",
        "  uint32_t color_rgb;",
        "};",
        "",
        "struct BuiltinWord {",
        "  const char* id;",
        "  uint8_t unit_index;",
        "  const char* word;",
        "  const char* pos;",
        "  const char* zh;",
        "  const char* sentence;",
        "  const char* cloze;",
        "  const char* sentence_zh;",
        "};",
        "",
        f"constexpr size_t kBuiltinUnitCount = {len(json_units)};",
        f"constexpr size_t kBuiltinWordCount = {len(flat_words)};",
        "",
        "static const BuiltinUnit kBuiltinUnits[kBuiltinUnitCount] = {",
    ]

    for u in json_units:
        lines.append(
            f'  {{"{c_escape(u["id"])}", "{c_escape(u["title_zh"])}", "{c_escape(u["title_en"])}", {u["color"]}u}},'
        )
    lines.append("};")
    lines.append("")
    lines.append("static const BuiltinWord kBuiltinWords[kBuiltinWordCount] = {")

    for w in flat_words:
        lines.append(
            f'  {{"{c_escape(w["id"])}", {w["unit_index"]}, '
            f'"{c_escape(w["word"])}", "{c_escape(w["pos"])}", "{c_escape(w["zh"])}", '
            f'"{c_escape(w["sentence"])}", "{c_escape(w["cloze"])}", "{c_escape(w["sentence_zh"])}"}},'
        )

    lines.append("};")
    lines.append("")
    lines.append("}  // namespace trainer")
    lines.append("")

    header_path = SRC_DIR / "vocab_builtin.h"
    header_path.write_text("\n".join(lines), encoding="utf-8")
    print(f"Generated {json_path} ({len(flat_words)} words) and {header_path}")


if __name__ == "__main__":
    main()
