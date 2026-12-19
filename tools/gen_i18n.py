#!/usr/bin/env python3
"""Generate HCM i18n translation tables (src/i18n_strings.inc) and 16x16 2bpp CJK glyph atlas (src/i18n_font.inc)."""

from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]

# (english_key, zh_cn, zh_tw)
TRANSLATIONS = [
    # Header / Branding / Tabs / Context Titles
    ("HYRULE CHEAT MENU", "海拉鲁金手指", "海拉魯金手指"),
    ("STANDALONE CHEAT MENU FOR OOTR", "时之笛独立金手指菜单", "時之笛獨立金手指選單"),
    ("CHEATS", "金手指", "金手指"),
    ("FAST TRAVEL", "快速传送", "快速傳送"),
    ("ITEM MANAGER", "物品管理", "物品管理"),
    ("INVENTORY", "物品栏", "物品欄"),
    ("ADULT LINK", "成年林克", "成年林克"),
    ("YOUNG LINK", "少年林克", "少年林克"),
    ("CONTEXT", "说明", "說明"),
    ("R3 OPEN / CLOSE", "R3 打开/关闭", "R3 開啟/關閉"),

    # Badges / States
    ("ON", "开", "開"),
    ("OFF", "关", "關"),
    ("OWNED", "已拥有", "已擁有"),
    ("NOT OWNED", "未拥有", "未擁有"),
    ("LOCKED", "锁定", "鎖定"),
    ("UNSUP", "不支持", "不支援"),
    ("FAV", "收藏", "收藏"),
    ("EXPERIMENTAL", "实验性", "實驗性"),

    # Cheat sections
    ("Player Cheats", "角色作弊", "角色作弊"),
    ("Movement Cheats", "移动作弊", "移動作弊"),
    ("Combat Cheats", "战斗作弊", "戰鬥作弊"),
    ("Camera & World", "镜头与世界", "鏡頭與世界"),
    ("WORLD CHEATS", "世界作弊", "世界作弊"),

    # Cheat names
    ("God Mode", "无敌模式", "無敵模式"),
    ("Infinite Rupees", "无限卢比", "無限盧比"),
    ("Infinite Items", "无限道具", "無限道具"),
    ("Infinite Magic", "无限魔力", "無限魔力"),
    ("Movement Speed", "移动速度", "移動速度"),
    ("Fly Mode", "飞行模式", "飛行模式"),
    ("Flight Speed", "飞行速度", "飛行速度"),
    ("Noclip", "穿墙模式", "穿牆模式"),
    ("One Hit Kill", "一击必杀", "一擊必殺"),
    ("Damage Multiplier", "伤害倍率", "傷害倍率"),
    ("Free Camera", "自由视角", "自由視角"),
    ("Item Manager", "物品管理", "物品管理"),
    ("Increased Luck", "幸运提升", "幸運提升"),

    # Cheat descriptions
    ("Refills your existing hearts.", "自动补满当前已解锁的红心。", "自動補滿目前已解鎖的紅心。"),
    ("Protects ordinary life damage.", "免疫常规生命值扣减。", "免疫常規生命值扣減。"),
    ("Fills the current wallet.", "补满当前钱包卢比。", "補滿目前錢包盧比。"),
    ("Respects unlocked capacity.", "遵循当前已解锁的钱包上限。", "遵循目前已解鎖的錢包上限。"),
    ("Refills eligible owned ammunition.", "自动补满已拥有的弹药与消耗品。", "自動補滿已擁有的彈藥與消耗品。"),
    ("Respects age and capacity upgrades.", "遵循当前年龄与容量上限。", "遵循目前年齡與容量上限。"),
    ("Refills an unlocked magic meter.", "自动补满已解锁的魔力槽。", "自動補滿已解鎖的魔力槽。"),
    ("Requires the fairy magic upgrade.", "需先解锁大妖精魔力能力。", "需先解鎖大妖精魔力能力。"),
    ("Scales ordinary movement.", "调整常规移动速度。", "調整常規移動速度。"),
    ("Walking, running, swimming and climbing.", "对行走、奔跑、游泳与攀爬生效。", "對行走、奔跑、游泳與攀爬生效。"),
    ("Left stick moves. RT up, LT down.", "左摇杆移动，ZR上升，ZL下降。", "左搖桿移動，ZR上升，ZL下降。"),
    ("OFF lands naturally and protects one fall.", "关闭后自然落地并免除一次坠落伤害。", "關閉後自然落地並免除一次墜落傷害。"),
    ("Independent flight movement speed.", "独立调整飞行时的移动速度。", "獨立調整飛行時的移動速度。"),
    ("Six settings from 1x to 10x.", "提供1x至10x共六档速度。", "提供1x至10x共六檔速度。"),
    ("Pass walls on foot. Add Fly for full clip.", "步行穿墙；配合飞行可自由穿越地形。", "步行穿牆；配合飛行可自由穿越地形。"),
    ("OFF restores checked collision.", "关闭后自动恢复安全碰撞。", "關閉後自動恢復安全碰撞。"),
    ("One valid hit defeats supported ordinary enemies.", "有效攻击一击击败支持的普通敌人。", "有效攻擊一擊擊敗支援的普通敵人。"),
    ("Bosses and scripted actors stay protected.", "Boss与剧情角色不受影响。", "Boss與劇情角色不受影響。"),
    ("Scales supported attacks from Link.", "按倍率放大林克的常规攻击伤害。", "按倍率放大林克的常規攻擊傷害。"),
    ("One Hit Kill overrides; your multiplier stays selected.", "开启一击必杀时优先，倍率设置保留。", "開啟一擊必殺時優先，倍率設定保留。"),
    ("One Hit Kill overrides. Your multiplier resumes when OFF.", "一击必杀优先生效，关闭后恢复倍率。", "一擊必殺優先生效，關閉後恢復倍率。"),
    ("Left stick moves, right stick rotates. RT up, LT down.", "左摇杆移动，右摇杆旋转，ZR升ZL降。", "左搖桿移動，右搖桿旋轉，ZR升ZL降。"),
    ("R3 and B together exit at any time.", "随时同时按R3+B即可退出自由视角。", "隨時同時按R3+B即可退出自由視角。"),
    ("Safe inventory tools.", "安全物品栏管理工具。", "安全物品欄管理工具。"),
    ("Confirmed ownership and quantity changes.", "需确认后修改拥有状态与数量。", "需確認後修改擁有狀態與數量。"),
    ("Guaranteed Rupees from ordinary grass: 85% Green, 15% Blue.", "割普通草必掉卢比：85%绿、15%蓝。", "割普通草必掉盧比：85%綠、15%藍。"),

    # Item categories
    ("Weapons", "武器", "武器"),
    ("Shields", "盾牌", "盾牌"),
    ("Equipment", "装备", "裝備"),
    ("Consumables", "消耗品", "消耗品"),
    ("Ammunition", "弹药", "彈藥"),

    # 21 Inventory items
    ("Kokiri Sword", "科奇里之剑", "科奇里之劍"),
    ("Fairy Bow", "妖精之弓", "妖精之弓"),
    ("Fairy Slingshot", "妖精弹弓", "妖精彈弓"),
    ("Boomerang", "回旋镖", "迴力鏢"),
    ("Hookshot", "钩索", "鉤索"),
    ("Longshot", "长钩索", "長鉤索"),
    ("Megaton Hammer", "百万吨重锤", "百萬噸重錘"),
    ("Deku Shield", "德库盾", "德庫盾"),
    ("Hylian Shield", "海利亚盾", "海利亞盾"),
    ("Mirror Shield", "镜盾", "鏡盾"),
    ("Goron Tunic", "鼓隆之服", "鼓隆之服"),
    ("Zora Tunic", "卓拉之服", "卓拉之服"),
    ("Iron Boots", "铁靴", "鐵靴"),
    ("Hover Boots", "浮空靴", "浮空靴"),
    ("Deku Sticks", "德库木棒", "德庫木棒"),
    ("Deku Nuts", "德库坚果", "德庫堅果"),
    ("Magic Beans", "魔法豆", "魔法豆"),
    ("Arrows", "弓箭", "弓箭"),
    ("Bombs", "炸弹", "炸彈"),
    ("Deku Seeds", "德库种子", "德庫種子"),
    ("Bombchus", "炸弹鼠", "炸彈鼠"),

    # 37 Travel groups
    ("Favorites", "收藏夹", "收藏夾"),
    ("Hyrule Field", "海拉鲁平原", "海拉魯平原"),
    ("Lake Hylia", "海利亚湖", "海利亞湖"),
    ("Lon Lon Ranch", "隆隆牧场", "隆隆牧場"),
    ("Market", "城下町", "城下町"),
    ("Temple of Time", "时之神殿", "時之神殿"),
    ("Kakariko Village", "卡卡利科村", "卡卡利科村"),
    ("Graveyard", "墓地", "墓地"),
    ("Kokiri Forest", "科奇里森林", "科奇里森林"),
    ("Lost Woods", "迷失森林", "迷失森林"),
    ("Sacred Forest Meadow", "森林圣域", "森林聖域"),
    ("Death Mountain Trail", "死亡山脉登山道", "死亡山脈登山道"),
    ("Goron City", "鼓隆城", "鼓隆城"),
    ("Death Mountain Crater", "死亡山脉火山口", "死亡山脈火山口"),
    ("Zora's River", "卓拉河", "卓拉河"),
    ("Zora's Domain", "卓拉领地", "卓拉領地"),
    ("Zora's Fountain", "卓拉泉", "卓拉泉"),
    ("Gerudo Valley", "格鲁德峡谷", "格魯德峽谷"),
    ("Gerudo's Fortress", "格鲁德要塞", "格魯德要塞"),
    ("Haunted Wasteland", "幻影沙漠", "幻影沙漠"),
    ("Desert Colossus", "沙漠巨像", "沙漠巨像"),
    ("Dungeons", "迷宫", "迷宮"),
    ("Inside the Deku Tree", "德库树内部", "德庫樹內部"),
    ("Dodongo's Cavern", "恐龙洞窟", "恐龍洞窟"),
    ("Jabu-Jabu's Belly", "贾布贾布腹中", "賈布賈布腹中"),
    ("Forest Temple", "森林神殿", "森林神殿"),
    ("Fire Temple", "炎之神殿", "炎之神殿"),
    ("Water Temple", "水之神殿", "水之神殿"),
    ("Shadow Temple", "暗之神殿", "暗之神殿"),
    ("Spirit Temple", "魂之神殿", "魂之神殿"),
    ("Bottom of the Well", "井底", "井底"),
    ("Ice Cavern", "冰之洞窟", "冰之洞窟"),
    ("Gerudo Training Ground", "格鲁德修练场", "格魯德修練場"),
    ("Inside Ganon's Castle", "加农城堡内部", "加農城堡內部"),
    ("Special Locations", "特殊地点", "特殊地點"),
    ("Hyrule Castle", "海拉鲁城堡", "海拉魯城堡"),
    ("Ganon's Castle (outside)", "加农城堡外部", "加農城堡外部"),

    # 98 Unique destination labels (covering all 214 destinations)
    ("Return to Previous Location", "返回上一个安全位置", "返回上一個安全位置"),
    ("Back entrance", "后门入口", "後門入口"),
    ("Back of the graveyard", "墓地后方", "墓地後方"),
    ("Before the boss room", "Boss房门前", "Boss房門前"),
    ("Blue warp arrival", "蓝色传送阵落点", "藍色傳送陣落點"),
    ("Boat room (story spot)", "乘船室(剧情点)", "乘船室(劇情點)"),
    ("Bolero of Fire warp", "炎之博莱罗传送点", "炎之博萊羅傳送點"),
    ("Bombchu bowling alley", "炸弹鼠保龄球馆", "炸彈鼠保齡球館"),
    ("Boss room (Fire Medallion)", "Boss房(炎之徽章)", "Boss房(炎之徽章)"),
    ("Boss room (Forest Medallion)", "Boss房(森之徽章)", "Boss房(森之徽章)"),
    ("Boss room (Goron Ruby)", "Boss房(鼓隆红宝石)", "Boss房(鼓隆紅寶石)"),
    ("Boss room (Kokiri Emerald)", "Boss房(科奇里翡翠)", "Boss房(科奇里翡翠)"),
    ("Boss room (Shadow Medallion)", "Boss房(暗之徽章)", "Boss房(暗之徽章)"),
    ("Boss room (Water Medallion)", "Boss房(水之徽章)", "Boss房(水之徽章)"),
    ("Boss room (Zora's Sapphire)", "Boss房(卓拉蓝宝石)", "Boss房(卓拉藍寶石)"),
    ("Castle door (enters castle)", "城堡大门(进入城堡)", "城堡大門(進入城堡)"),
    ("Central hall (barriers)", "中央大厅(结界)", "中央大廳(結界)"),
    ("Clearing 1", "林间空地1", "林間空地1"),
    ("Clearing 2", "林间空地2", "林間空地2"),
    ("Clearing 3", "林间空地3", "林間空地3"),
    ("Clearing 4", "林间空地4", "林間空地4"),
    ("Cucco game start", "抓咕咕鸡起点", "抓咕咕雞起點"),
    ("Dampe's grave (inside)", "丹培之墓(内部)", "丹培之墓(內部)"),
    ("Deep inside (Dead Hand's room)", "深处(死手房间)", "深處(死手房間)"),
    ("Deku Tree Sprout (temple warp)", "德库树幼苗(神殿传送)", "德庫樹幼苗(神殿傳送)"),
    ("Deku Tree path (story spot)", "德库树小径(剧情点)", "德庫樹小徑(劇情點)"),
    ("Diving game", "潜水小游戏", "潛水小遊戲"),
    ("Dodongo's Cavern door", "恐龙洞窟入口", "恐龍洞窟入口"),
    ("Dream return spot", "梦境返回点", "夢境返回點"),
    ("Entrance", "入口", "入口"),
    ("Entrance hall", "入口大厅", "入口大廳"),
    ("Entrance stairs", "入口阶梯", "入口階梯"),
    ("Epona race start", "艾波娜赛马起点", "艾波娜賽馬起點"),
    ("Fishing pond", "钓鱼池", "釣魚池"),
    ("Fortress gate (exits wasteland)", "要塞大门(出沙漠)", "要塞大門(出沙漠)"),
    ("Fortress side", "要塞侧", "要塞側"),
    ("Fountain (story spot)", "泉边(剧情点)", "泉邊(劇情點)"),
    ("From Death Mountain Trail", "来自死亡山脉登山道", "來自死亡山脈登山道"),
    ("From Desert Colossus", "来自沙漠巨像", "來自沙漠巨像"),
    ("From Dodongo's Cavern", "来自恐龙洞窟", "來自恐龍洞窟"),
    ("From Ganon's Castle", "来自加农城堡", "來自加農城堡"),
    ("From Gerudo Valley", "来自格鲁德峡谷", "來自格魯德峽谷"),
    ("From Gerudo river", "来自格鲁德河", "來自格魯德河"),
    ("From Gerudo's Fortress", "来自格鲁德要塞", "來自格魯德要塞"),
    ("From Goron City", "来自鼓隆城", "來自鼓隆城"),
    ("From Hyrule Castle", "来自海拉鲁城堡", "來自海拉魯城堡"),
    ("From Hyrule Field", "来自海拉鲁平原", "來自海拉魯平原"),
    ("From Jabu-Jabu", "来自贾布贾布", "來自賈布賈布"),
    ("From Kakariko", "来自卡卡利科村", "來自卡卡利科村"),
    ("From Kokiri Forest", "来自科奇里森林", "來自科奇里森林"),
    ("From Lake Hylia", "来自海利亚湖", "來自海利亞湖"),
    ("From Zora's Domain", "来自卓拉领地", "來自卓拉領地"),
    ("From Zora's Fountain", "来自卓拉泉", "來自卓拉泉"),
    ("From Zora's River", "来自卓拉河", "來自卓拉河"),
    ("From inside the castle", "来自城堡内部", "來自城堡內部"),
    ("From the Bottom of the Well", "来自井底", "來自井底"),
    ("From the Deku Tree", "来自德库树", "來自德庫樹"),
    ("From the Fire Temple", "来自炎之神殿", "來自炎之神殿"),
    ("From the Forest Temple", "来自森林神殿", "來自森林神殿"),
    ("From the Graveyard", "来自墓地", "來自墓地"),
    ("From the Ice Cavern", "来自冰之洞窟", "來自冰之洞窟"),
    ("From the Ice Cavern (lower)", "来自冰之洞窟(下层)", "來自冰之洞窟(下層)"),
    ("From the Lost Woods", "来自迷失森林", "來自迷失森林"),
    ("From the Market", "来自城下町", "來自城下町"),
    ("From the Sacred Meadow", "来自森林圣域", "來自森林聖域"),
    ("From the Shadow Temple", "来自暗之神殿", "來自暗之神殿"),
    ("From the Training Ground", "来自修练场", "來自修練場"),
    ("From the Wasteland", "来自幻影沙漠", "來自幻影沙漠"),
    ("From the crater", "来自火山口", "來自火山口"),
    ("Front of the graveyard", "墓地前方", "墓地前方"),
    ("House", "民居", "民居"),
    ("Lakeside lab", "湖畔研究所", "湖畔研究所"),
    ("Left hand door (upper floor)", "左手门(上层)", "左手門(上層)"),
    ("Link's house", "林克之家", "林克之家"),
    ("Lower river", "河流下游", "河流下游"),
    ("Main hall (story spot)", "主厅(剧情点)", "主廳(劇情點)"),
    ("Mid-boss room", "中Boss房", "中Boss房"),
    ("Minuet of Forest warp", "森林小步舞曲传送点", "森林小步舞曲傳送點"),
    ("Near the entrance", "入口附近", "入口附近"),
    ("Outside the drawbridge", "吊桥外", "吊橋外"),
    ("Potion shop", "药水店", "藥水店"),
    ("Prelude of Light warp", "光之序曲传送点", "光之序曲傳送點"),
    ("Requiem of Spirit warp", "魂之镇魂曲传送点", "魂之鎮魂曲傳送點"),
    ("Right hand door (upper floor)", "右手门(上层)", "右手門(上層)"),
    ("Serenade warp", "水之小夜曲传送点", "水之小夜曲傳送點"),
    ("Shooting gallery", "射箭场", "射箭場"),
    ("Spirit Temple door", "魂之神殿入口", "魂之神殿入口"),
    ("Statue room (story spot)", "雕像室(剧情点)", "雕像室(劇情點)"),
    ("Statue's left hand", "巨像左手", "巨像左手"),
    ("Statue's right hand", "巨像右手", "巨像右手"),
    ("Tent area (race start)", "帐篷区(赛跑起点)", "帳篷區(賽跑起點)"),
    ("Tower top (Ganondorf's room)", "塔顶(加农多夫房间)", "塔頂(加農多夫房間)"),
    ("Trail return spot", "登山道返回点", "登山道返回點"),
    ("Treasure chest game", "宝箱小游戏", "寶箱小遊戲"),
    ("Valley river (from the lake)", "峡谷河口(来自湖畔)", "峽谷河口(來自湖畔)"),
    ("Wasteland edge", "沙漠边缘", "沙漠邊緣"),
    ("Water Temple door", "水之神殿入口", "水之神殿入口"),
    ("Windmill (from the Graveyard)", "风车(来自墓地)", "風車(來自墓地)"),
    ("Windmill tunnel end", "风车通道尽头", "風車通道盡頭"),

    # Overlay context / hints / tags / confirmations
    ("Expand a category to browse its controls.", "展开分类查看对应选项。", "展開分類查看對應選項。"),
    ("D-pad selects. A opens or collapses.", "方向键选择，A键展开或收起。", "方向鍵選擇，A鍵展開或收起。"),
    ("A Expand / LB-RB Tabs / B Close", "A 展开 / L-R 切换 / B 关闭", "A 展開 / L-R 切換 / B 關閉"),
    ("GAMEPLAY PAUSED", "游戏已暂停", "遊戲已暫停"),
    ("REMOVE ITEM. Quantity: ", "移除物品 数量: ", "移除物品 數量: "),
    ("ADD ITEM. Quantity: ", "添加物品 数量: ", "新增物品 數量: "),
    ("SET ITEM QUANTITY: ", "设置数量: ", "設定數量: "),
    (". Initializes the native 30-seed bag.", "。将自动初始化30发种子袋。", "。將自動初始化30發種子袋。"),
    (". This changes the current inventory.", "。将修改当前物品栏。", "。將修改目前物品欄。"),
    ("CONFIRM ITEM CHANGE", "确认物品修改", "確認物品修改"),
    ("A Confirm Change / B Cancel / R3 Close", "A 确认修改 / B 取消 / R3 关闭", "A 確認修改 / B 取消 / R3 關閉"),
    ("Restore the recorded safe position.", "返回已记录的安全地面位置。", "返回已記錄的安全地面位置。"),
    ("CONFIRM TRAVEL", "确认传送", "確認傳送"),
    ("A Confirm Travel / B Cancel / R3 Close", "A 确认传送 / B 取消 / R3 关闭", "A 確認傳送 / B 取消 / R3 關閉"),
    ("Experimental functionality.", "实验性功能。", "實驗性功能。"),
    ("A accepts for this game session.", "按A在本次会话中启用。", "按A在本次工作階段中啟用。"),
    ("CONFIRM ACTION", "确认操作", "確認操作"),
    ("A Accept / B Close", "A 确认 / B 关闭", "A 確認 / B 關閉"),
    ("Currently unavailable.", "当前不可用。", "目前不可用。"),
    ("Requires an unlocked magic meter.", "需先解锁魔力槽。", "需先解鎖魔力槽。"),
    ("Wait for a supported gameplay camera.", "请等待常规游戏镜头就绪。", "請等待常規遊戲鏡頭就緒。"),
    ("Unsupported attack integration.", "当前攻击钩子未就绪。", "目前攻擊鉤子未就緒。"),
    ("Requires supported travel and safe ground.", "需传送功能就绪且站在安全地面。", "需傳送功能就緒且站在安全地面。"),
    ("Safe integration required.", "需等待安全状态就绪。", "需等待安全狀態就緒。"),
    ("Left-Right Adjust / LB-RB Tabs / B Close", "左右 调整 / L-R 切换 / B 关闭", "左右 調整 / L-R 切換 / B 關閉"),
    ("A Toggle / LB-RB Tabs / B Close", "A 开关 / L-R 切换 / B 关闭", "A 開關 / L-R 切換 / B 關閉"),
    ("Inventory unavailable. Wait for safe gameplay.", "物品栏暂不可用，请等待安全游玩状态。", "物品欄暫不可用，請等待安全遊玩狀態。"),
    ("This item is restricted to the other age.", "此物品仅限另一年龄段使用。", "此物品僅限另一年齡段使用。"),
    ("No verified safe operation. Check capacity or reload after an uncertain update.", "暂无安全操作，请检查上限或重新读档。", "暫無安全操作，請檢查上限或重新讀檔。"),
    ("Disable Infinite Items before editing quantities.", "修改数量前请先关闭无限道具。", "修改數量前請先關閉無限道具。"),
    ("First grant initializes the native 30-seed bag. Left-Right drafts quantity.", "首次添加会初始化30发种子袋，左右调数量。", "首次新增會初始化30發種子袋，左右調數量。"),
    ("Add or remove stock within native capacity. Left-Right drafts quantity; X refills.", "在容量上限内调整数量，左右微调，X补满。", "在容量上限內調整數量，左右微調，X補滿。"),
    ("Edit real equipment ownership. Removal restores valid native equipment.", "修改真实装备拥有状态，移除会还原合法装备。", "修改真實裝備擁有狀態，移除會還原合法裝備。"),
    ("OWNED / REMOVE ITEM", "已拥有 / 移除物品", "已擁有 / 移除物品"),
    ("NOT OWNED / ADD ITEM", "未拥有 / 添加物品", "未擁有 / 新增物品"),
    ("DRAFT / NOT APPLIED", "草稿 / 尚未应用", "草稿 / 尚未套用"),
    ("LB-RB Tabs / B Category / R3 Close", "L-R 切换 / B 返回分类 / R3 关闭", "L-R 切換 / B 返回分類 / R3 關閉"),
    ("Left-Right Qty / A Apply / X Fill / Y Remove", "左右 调数 / A 应用 / X 补满 / Y 清空", "左右 調數 / A 套用 / X 補滿 / Y 清空"),
    ("A REMOVE ITEM / LB-RB Tabs / B Category", "A 移除物品 / L-R 切换 / B 返回", "A 移除物品 / L-R 切換 / B 返回"),
    ("A ADD ITEM / LB-RB Tabs / B Category", "A 添加物品 / L-R 切换 / B 返回", "A 新增物品 / L-R 切換 / B 返回"),
    ("Browse equipment and ammunition.", "浏览装备、消耗品与弹药。", "瀏覽裝備、消耗品與彈藥。"),
    ("Add or remove supported items. Every change requires confirmation.", "添加或移除支持的物品，每次改动均需确认。", "新增或移除支援的物品，每次改動均需確認。"),
    ("SAFE ITEM MANAGER", "安全物品管理", "安全物品管理"),
    ("A Expand / LB-RB Tabs / B Back", "A 展开 / L-R 切换 / B 返回", "A 展開 / L-R 切換 / B 返回"),
    ("A Travel / Y Favorite / X Age / B Region", "A 传送 / Y 收藏 / X 年龄 / B 返回", "A 傳送 / Y 收藏 / X 年齡 / B 返回"),
    ("Return to the last safe position.", "传送回上一个记录的安全地面位置。", "傳送回上一個記錄的安全地面位置。"),
    ("No safe return location stored.", "尚未记录可返回的安全位置。", "尚未記錄可返回的安全位置。"),
    ("Cleared when a save is loaded.", "重新读档后将自动清空。", "重新讀檔後將自動清空。"),
    ("A Select / X Age / LB-RB Tabs / B Close", "A 选择 / X 年龄 / L-R 切换 / B 关闭", "A 選擇 / X 年齡 / L-R 切換 / B 關閉"),
    ("No Favorites yet. Use Y on a destination.", "暂无收藏，选中地点按Y键添加。", "暫無收藏，選中地點按Y鍵新增。"),
    ("Open a region, then choose an entrance.", "先展开区域，再选择具体入口。", "先展開區域，再選擇具體入口。"),
    ("Age lists and Favorites are remembered.", "年龄列表与收藏夹状态会自动记住。", "年齡列表與收藏夾狀態會自動記住。"),
    ("A Open-Close / X Age / B Back / R3 Close", "A 展开 / X 年龄 / B 返回 / R3 关闭", "A 展開 / X 年齡 / B 返回 / R3 關閉"),

    # Notices across menu / travel / noclip / flight / inventory / guest
    ("Removed from Favorites.", "已从收藏夹移除。", "已從收藏夾移除。"),
    ("Added to Favorites.", "已添加到收藏夹。", "已新增至收藏夾。"),
    ("No verified safe inventory operation is available.", "当前没有可用的安全物品操作。", "目前沒有可用的安全物品操作。"),
    ("Disable Infinite Items before editing.", "修改前请先关闭无限道具。", "修改前請先關閉無限道具。"),
    ("Free Camera OFF. Native camera restored.", "自由视角已关闭，已恢复原生镜头。", "自由視角已關閉，已恢復原生鏡頭。"),
    ("Free Camera stopped for a safe native transition.", "场景切换，自由视角已安全退出。", "場景切換，自由視角已安全退出。"),
    ("Save held during movement, travel or item update.", "移动/传送/改物品期间已拦截存档。", "移動/傳送/改物品期間已攔截存檔。"),
    ("Unknown destination.", "未知目的地。", "未知目的地。"),
    ("River exit returns to Lake Hylia.", "该河口出口会直接返回海利亚湖。", "該河口出口會直接返回海利亞湖。"),
    ("River exit immediately leaves the valley.", "该河口出口会直接离开峡谷。", "該河口出口會直接離開峽谷。"),
    ("Requires Gerudo training-ground access.", "需先获得格鲁德修练场通行资格。", "需先獲得格魯德修練場通行資格。"),
    ("Travel signatures differ. Further requests stopped.", "传送特征不匹配，已停止后续请求。", "傳送特徵不匹配，已停止後續請求。"),
    ("Travel signatures differ. Activation disabled.", "传送特征不匹配，已禁用激活。", "傳送特徵不匹配，已停用啟用。"),
    ("No verified return location is available.", "没有可用的安全返回位置。", "沒有可用的安全返回位置。"),
    ("Unknown destination. Travel cancelled.", "未知目的地，传送已取消。", "未知目的地，傳送已取消。"),
    ("Stand on safe ground before travelling.", "请先站在安全地面上再进行传送。", "請先站在安全地面上再進行傳送。"),
    ("Travel timed out. Let the game finish.", "传送超时，请等待游戏加载完成。", "傳送逾時，請等待遊戲載入完成。"),
    ("The game refused the travel request.", "游戏拒绝了此次传送请求。", "遊戲拒絕了此次傳送請求。"),
    ("Link age did not change. Travel stopped.", "林克年龄未切换，传送已中止。", "林克年齡未切換，傳送已中止。"),
    ("Arrival changed scene. Travel stopped.", "到达后场景发生变化，传送已结束。", "到達後場景發生變化，傳送已結束。"),
    ("Returned to the last safe ground position.", "已返回上一个安全地面位置。", "已返回上一個安全地面位置。"),
    ("Travel completed. Return location stored.", "传送完成，已记录返回位置。", "傳送完成，已記錄返回位置。"),
    ("Travel completed. Last safe Return retained.", "传送完成，保留上次安全返回点。", "傳送完成，保留上次安全返回點。"),
    ("Travel completed. No dry Return captured.", "传送完成，未记录干燥返回点。", "傳送完成，未記錄乾燥返回點。"),
    ("Travel cancelled by a world transition.", "世界切换，传送已取消。", "世界切換，傳送已取消。"),
    ("Ground recovery is busy. Noclip remains ON.", "地面恢复中，穿墙模式保持开启。", "地面恢復中，穿牆模式保持開啟。"),
    ("Collision restored at a checked nearby position.", "已在附近安全位置恢复碰撞。", "已在附近安全位置恢復碰撞。"),
    ("Noclip OFF returned to the last clear position.", "关闭穿墙，已回到上一个安全位置。", "關閉穿牆，已回到上一個安全位置。"),
    ("Recovery unconfirmed. Noclip remains ON.", "恢复未确认，穿墙模式保持开启。", "恢復未確認，穿牆模式保持開啟。"),
    ("Ground recovery unconfirmed. Travel cancelled.", "地面恢复未确认，传送已取消。", "地面恢復未確認，傳送已取消。"),
    ("Checking a safe position to restore collision.", "正在检测安全位置以恢复碰撞。", "正在檢測安全位置以恢復碰撞。"),
    ("Floor safety: release or turn away.", "地面安全保护：请松开摇杆或转向。", "地面安全保護：請鬆開搖桿或轉向。"),
    ("Safe recovery refused. Fly restored; choose safe ground.", "安全恢复被拒，已保持飞行请另选地面。", "安全恢復被拒，已保持飛行請另選地面。"),
    ("Land or disable Fly Mode before travelling.", "传送前请先降落或关闭飞行模式。", "傳送前請先降落或關閉飛行模式。"),
    ("Land before travelling.", "传送前请先安全落地。", "傳送前請先安全落地。"),
    ("Safe recovery is busy. Fly Mode remains on.", "安全恢复中，飞行模式保持开启。", "安全恢復中，飛行模式保持開啟。"),
    ("Landing unconfirmed. Safe-ground recovery requested.", "落地未确认，已请求安全地面恢复。", "落地未確認，已請求安全地面恢復。"),
    ("Landing unconfirmed. Fly restored; choose safe ground.", "落地未确认，已恢复飞行请另选地面。", "落地未確認，已恢復飛行請另選地面。"),
    ("Inventory change verified.", "物品栏修改已生效。", "物品欄修改已生效。"),
    ("Quantity is already correct.", "当前数量已是目标值。", "目前數量已是目標值。"),
    ("Inventory is unavailable.", "物品栏当前不可用。", "物品欄目前不可用。"),
    ("Inventory changed. Review and confirm again.", "物品栏已变化，请复核后再次确认。", "物品欄已變化，請覆核後再次確認。"),
    ("No verified safe operation for this item.", "此物品暂无安全修改方式。", "此物品暫無安全修改方式。"),
    ("Unavailable for Link's current age.", "当前林克年龄无法使用此物品。", "目前林克年齡無法使用此物品。"),
    ("This item has no stock.", "此物品当前库存为空。", "此物品目前庫存為空。"),
    ("Quantity exceeds the unlocked capacity.", "数量超出当前已解锁的上限。", "數量超出目前已解鎖的上限。"),
    ("Confirm this inventory change first.", "请先确认本次物品栏修改。", "請先確認本次物品欄修改。"),
    ("Turn Infinite Items OFF before editing.", "编辑前请先关闭无限道具。", "編輯前請先關閉無限道具。"),
    ("Inventory uncertain. Reload a save before further edits.", "物品状态不确定，请重新读档后再改。", "物品狀態不確定，請重新讀檔後再改。"),
    ("Applying native inventory change...", "正在应用物品栏修改...", "正在套用物品欄修改..."),
    ("Update timed out. Reload a save before further edits.", "修改超时，请重新读档后再继续编辑。", "修改逾時，請重新讀檔後再繼續編輯。"),
    ("Wait for the pending inventory change.", "请等待当前物品修改完成。", "請等待目前物品修改完成。"),
    ("Remove the other Hookshot or Longshot first; they share an inventory slot.", "钩索与长钩索共用槽位，请先移除另一个。", "鉤索與長鉤索共用槽位，請先移除另一個。"),
    ("Remove this tool's ammunition in Item Manager first.", "请先在物品管理中清空该武器的弹药。", "請先在物品管理中清空該武器的彈藥。"),
    ("Add the matching Bow or Slingshot in Item Manager first.", "请先在物品管理中添加对应的弓或弹弓。", "請先在物品管理中新增對應的弓或彈弓。"),

    # Language indicator pill
    ("[-] EN", "[-] 简体", "[-] 繁體"),
]


def fnv1a(text: str) -> int:
    h = 2166136261
    for b in text.encode("utf-8"):
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def c_escape(text: str) -> str:
    out = []
    for b in text.encode("utf-8"):
        if b == 0x22:
            out.append('\\"')
        elif b == 0x5C:
            out.append("\\\\")
        elif 0x20 <= b <= 0x7E:
            out.append(chr(b))
        else:
            out.append(f"\\{b:03o}")
    return '"' + "".join(out) + '"'


def generate_strings():
    seen_en = set()
    rows = []
    for en, zh_cn, zh_tw in TRANSLATIONS:
        assert en not in seen_en, f"Duplicate English key: {en!r}"
        seen_en.add(en)
        rows.append((fnv1a(en), en, zh_cn, zh_tw))
    rows.sort(key=lambda r: (r[0], r[1]))
    # Ensure strict hash ordering; collisions are handled safely by linear probe in lookup
    out = [
        "/* Auto-generated by tools/gen_i18n.py. Do not edit by hand. */",
        "typedef struct { uint32_t hash; const char *en, *zh_cn, *zh_tw; } I18nEntry;",
        f"static const I18nEntry i18n_entries[{len(rows)}] = {{",
    ]
    for h, en, zh_cn, zh_tw in rows:
        out.append(f"    {{0x{h:08x}u, {c_escape(en)}, {c_escape(zh_cn)}, {c_escape(zh_tw)}}},")
    out.append("};")
    (ROOT / "src/i18n_strings.inc").write_text("\n".join(out) + "\n", encoding="utf-8")
    print(f"Wrote {len(rows)} translation entries to src/i18n_strings.inc")


def render_glyph_16x16_2bpp(ch: str, font_sc, font_tc, prefer_tc: bool) -> bytes:
    font = font_tc if prefer_tc else font_sc
    # Render at 32x32 supersampled, then box-downsample to 16x16 with 2-bit coverage
    canvas = Image.new("L", (40, 40), 0)
    draw = ImageDraw.Draw(canvas)
    bbox = draw.textbbox((0, 0), ch, font=font)
    if not bbox or bbox[2] <= bbox[0] or bbox[3] <= bbox[1]:
        font = font_sc if prefer_tc else font_tc
        bbox = draw.textbbox((0, 0), ch, font=font)
    w = bbox[2] - bbox[0]
    h = bbox[3] - bbox[1]
    # Center inside 32x32 target box with slight margin
    ox = (32 - w) // 2 - bbox[0]
    oy = (32 - h) // 2 - bbox[1]
    draw.text((ox, oy), ch, fill=255, font=font)
    cropped = canvas.crop((0, 0, 32, 32))
    small = cropped.resize((16, 16), Image.Resampling.BOX)
    pixels = small.tobytes()
    # Quantize 0..255 to 2-bit (0..3) with crisp threshold curve so thin strokes stay bright
    packed = bytearray(64)
    for y in range(16):
        for x in range(16):
            v = pixels[y * 16 + x]
            if v < 36:
                q = 0
            elif v < 105:
                q = 1
            elif v < 185:
                q = 2
            else:
                q = 3
            idx = y * 4 + (x >> 2)
            packed[idx] |= q << ((x & 3) * 2)
    return bytes(packed)


def generate_font():
    sc_chars = set()
    tc_chars = set()
    for _, zh_cn, zh_tw in TRANSLATIONS:
        for ch in zh_cn:
            if ord(ch) >= 0x80:
                sc_chars.add(ch)
        for ch in zh_tw:
            if ord(ch) >= 0x80:
                tc_chars.add(ch)
    all_chars = sorted(sc_chars | tc_chars, key=ord)

    sc_path = Path("C:/Windows/Fonts/msyh.ttc")
    tc_path = Path("C:/Windows/Fonts/msjh.ttc")
    assert sc_path.exists(), f"Missing {sc_path}"
    assert tc_path.exists(), f"Missing {tc_path}"
    font_sc = ImageFont.truetype(str(sc_path), 28)
    font_tc = ImageFont.truetype(str(tc_path), 28)

    out = [
        "/* Auto-generated by tools/gen_i18n.py. 16x16 2bpp antialiased CJK glyphs. */",
        "typedef struct { uint32_t codepoint; uint8_t bitmap[64]; } CjkGlyph;",
        f"static const CjkGlyph cjk_glyphs[{len(all_chars)}] = {{",
    ]
    for ch in all_chars:
        prefer_tc = (ch in tc_chars) and (ch not in sc_chars)
        bits = render_glyph_16x16_2bpp(ch, font_sc, font_tc, prefer_tc)
        hex_bytes = ",".join(f"0x{b:02x}" for b in bits)
        out.append(f"    {{0x{ord(ch):04x}u, {{{hex_bytes}}}}},")
    out.append("};")
    (ROOT / "src/i18n_font.inc").write_text("\n".join(out) + "\n", encoding="utf-8")
    print(f"Wrote {len(all_chars)} unique CJK glyphs ({len(all_chars) * 68} bytes) to src/i18n_font.inc")


if __name__ == "__main__":
    generate_strings()
    generate_font()
