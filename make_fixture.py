from pathlib import Path
import json
# Each row: English, Russian, French. Every visible static string has a key.
terms = {
'chart':('Chart','Диаграмма','Diagramme'),'list':('List','Список','Liste'),'both':('Combined','Совмещённый','Combiné'),
'drives':('Drives','Накопители','Volumes'),'up':('↑ Up','↑ Выше','↑ Parent'),'demo':('Sample data · No disk access','Тестовые данные · Без доступа к диску','Données fictives · Aucun accès disque'),
'dark':('Dark','Тёмная','Sombre'),'light':('Light','Светлая','Claire'),'depth':('Depth','Глубина','Profondeur'),'used':('Used','Занято','Occupé'),'free':('Free','Свободно','Libre'),'gb':('GB','ГБ','Go'),
'empty':('No subfolders','Нет вложенных папок','Aucun sous-dossier'),
'language':('Language','Язык','Langue'),
'drive_c':('System (C:)','Система (C:)','Système (C:)'),'drive_d':('Data (D:)','Данные (D:)','Données (D:)'),'drive_e':('Archive (E:)','Архив (E:)','Archives (E:)'),
}
terms.update({'refresh': ('Refresh', 'Обновить', 'Actualiser'), 'missed_volumes': ('Volumes not shown', 'Не показано томов', 'Volumes non affichés')})
terms.update({'hidden': ('Not visible to the program', 'Не видно программе', 'Invisible pour le programme'), 'skip_links': ('links', 'ссылки', 'liens'), 'skip_denied': ('no access', 'нет доступа', 'accès refusé'), 'skip_volumes': ('other volumes', 'другие тома', 'autres volumes'), 'skip_cloud': ('cloud', 'облако', 'cloud'), 'skip_other': ('other', 'другое', 'autre'), 'start_scan': ('Scan', 'Сканировать', 'Analyser'), 'rescan': ('Rescan', 'Повторить', 'Réanalyser'), 'cancel_scan': ('Cancel', 'Отмена', 'Annuler'), 'select_scan': ('Select a volume and start scanning', 'Выберите накопитель и запустите сканирование', 'Choisissez un volume puis lancez l’analyse'), 'scanning': ('Scanning', 'Сканирование', 'Analyse en cours'), 'done_scan': ('Scan complete', 'Сканирование завершено', 'Analyse terminée'), 'cancelled_scan': ('Partial result (cancelled)', 'Неполный результат (отмена)', 'Résultat partiel (annulé)'), 'failed_scan': ('Unavailable / unsupported volume', 'Том недоступен или не поддерживается', 'Volume indisponible ou non pris en charge'), 'objects': ('Objects', 'Объекты', 'Objets'), 'skipped': ('Skipped', 'Пропущено', 'Ignorés'), 'duplicates': ('Hard links skipped', 'Повторные жёсткие ссылки', 'Liens physiques ignorés'), 'logical': ('Logical', 'Логический', 'Logique'), 'allocated': ('Allocated', 'Выделено', 'Alloué'), 'read_only': ('Metadata only · Read-only', 'Только метаданные · Чтение', 'Métadonnées · Lecture seule'), 'details': ('Details', 'Сведения', 'Détails'), 'no_volumes': ('No local volumes', 'Нет локальных накопителей', 'Aucun volume local'), 'byte_unit': ('B', 'Б', 'o'), 'kb_unit': ('KB', 'КБ', 'ko'), 'mb_unit': ('MB', 'МБ', 'Mo'), 'tb_unit': ('TB', 'ТБ', 'To')})
rows=[]
def add(key,names,parent,size=None,color=0,children=()):
 terms[key]=names
 i=len(rows);rows.append([key,parent,size,color])
 for j,(k,ns,s,ch) in enumerate(children):add(k,ns,i,s,(j if parent==i else color),ch)
 if size is None: rows[i][2]=sum(r[2] for r in rows if r[1]==i and r is not rows[i])
 return i
d=[
 ('photos',('Photos','Фотоархив','Photos'),None,[('film',('Film','Плёнка','Argentique'),None,[('y2026',('2026','2026','2026'),None,[('france',('France','Франция','France'),82,[]),('russia',('Russia','Россия','Russie'),60,[]),('italy',('Italy','Италия','Italie'),27,[])]),('y2025',('2025','2025','2025'),99,[]),('y2024',('2024','2024','2024'),42,[])]),('digital',('Digital','Цифровые','Numérique'),None,[('raw',('RAW','RAW','RAW'),100,[]),('jpeg',('JPEG','JPEG','JPEG'),23,[])]),('export',('Exports','Экспорт','Exports'),19,[])]),
 ('games',('Games','Игры','Jeux'),None,[('steam',('Steam','Steam','Steam'),None,[('fallout',('Fallout 76','Fallout 76','Fallout 76'),104,[]),('gta',('GTA V','GTA V','GTA V'),97,[]),('others',('Other','Прочее','Autres'),42,[])]),('gog',('GOG','GOG','GOG'),36,[])]),
 ('research',('Research','Исследования','Recherche'),None,[('xrd',('Diffraction','Дифракция','Diffraction'),None,[('maps',('Maps','Карты','Cartes'),45,[]),('scans',('Scans','Сканирования','Scans'),24,[])]),('microscopy',('Microscopy','Микроскопия','Microscopie'),38,[]),('papers',('Papers','Статьи','Articles'),13,[])]),
 ('videos',('Videos','Видео','Vidéos'),None,[('original',('Sources','Исходники','Sources'),68,[]),('editing',('Editing','Монтаж','Montage'),22,[])]),
 ('software',('Software','Программы','Logiciels'),None,[('tools',('Tools','Инструменты','Outils'),36,[]),('misc',('Other','Прочее','Autres'),17,[])]),
 ('docs',('Documents','Документы','Documents'),None,[('archived',('Archived','Архив','Archivés'),18,[]),('current',('Current','Текущие','Actuels'),12,[])])]
roots=[]
for key,children in [('drive_c',[('system',('Windows','Windows','Windows'),180,[]),('apps',('Applications','Приложения','Applications'),None,[('office',('Office','Office','Office'),70,[]),('dev',('Development','Разработка','Développement'),150,[])]),('user',('User files','Файлы пользователя','Fichiers utilisateur'),312,[])]),('drive_d',d),('drive_e',[('backup',('Backups','Резервные копии','Sauvegardes'),None,[('backup1',('2025','2025','2025'),410,[]),('backup2',('2026','2026','2026'),590,[])]),('old',('Old photos','Старые фотографии','Anciennes photos'),480,[])])]:
 i=len(rows);roots.append(i);add(key,terms[key],i,children=children)
Path('i18n').mkdir(exist_ok=True)
for i,lang in enumerate(['en','ru','fr']):
 p=Path(f'i18n/{lang}.json')
 if not p.exists(): p.write_text(json.dumps({k:v[i] for k,v in terms.items()},ensure_ascii=False,indent=2)+'\n',encoding='utf-8',newline='\n')
tables=[json.loads(Path(f'i18n/{l}.json').read_text(encoding='utf-8')) for l in ['en','ru','fr']]
for table in tables:
 if set(table)!=set(terms): raise ValueError('translation keys differ')
terms={k:tuple(t[k] for t in tables) for k in terms}
n=len(rows)
def lit(v):return json.dumps(v,ensure_ascii=False)
s='namespace bloodcell\n\n@derive(Copy, Eq) pub enum Lang { En, Ru, Fr }\n@derive(Copy, Eq) pub enum Key { '+', '.join(k.title().replace('_','') for k in terms)+' }\n'
s+='pub fn tr(k: Key, lang: Lang) -> str {\n match k {\n'
for k,v in terms.items():
 s+='  .'+k.title().replace('_','')+' => match lang { .En => '+lit(v[0])+', .Ru => '+lit(v[1])+', .Fr => '+lit(v[2])+' }\n'
s+=' }\n}\n'
s+='@derive(Copy) pub struct Node { key: Key, parent: u64, size: u64, hue: u64 }\n'
s+=f'pub const N: u64 = {n}u64\npub const ROOTS: [u64; 3] = {roots}\n'
s+=f'pub const NODES: [Node; {n}] = [\n'
for k,p,z,h in rows:s+=f' Node {{ key: .{k.title().replace("_","")}, parent: {p}u64, size: {z}u64, hue: {h}u64 }},\n'
s+=']\n'
# use generated constants as size literal for arrays if needed
Path('fixture.blood').write_text(s,encoding='utf-8',newline='\n')
