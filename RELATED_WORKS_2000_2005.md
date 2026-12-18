# Практическое применение и похожие работы, 2000–2005

Задач: (1) понять, есть ли практическое применение схеме «специализация двойной интерпретации» (работа А.В. Корлюкова и А.П. Немытых, 2002); (2) найти похожие работы 2000–2005, чтобы не изобретать велосипед.

**Короткий ответ: применение доказано и в 2000–2005 уже эксплуатировалось в трёх направлениях** — верификация протоколов, ускорение XSLT/XML-трансформаций, генерация компиляторов из интерпретаторов. Все ключевые ветки пройдены другими группами; ниже — карта с конкретными работами и системами.

© 2026. Обзор: Корлюков Павел Николаевич (Pavel Karliukou).

---

## 1. Направление A — линия SCP4 (Рефал): верификация систем

**Это самый сильный практический выход схемы «специализация интерпретатора» в 2000–2005.**

| Год | Работа | Суть |
|---|---|---|
| 2000 | SCP4 (Немытых, Турчин), исходники + онлайн-демо | сам инструмент |
| 2001 | Nemytykh, *Supercompiler Scp4: Use of Quasi-Distributive Laws in Program Transformation* | техника трансформаций |
| 2003–2004 | Nemytykh, *The Supercompiler SCP4: General Structure* (PSI'03, LNCS 2890; ПС 2004) | описание архитектуры |
| **2005** | **Lisitsa & Nemytykh, *Verification of Parameterized Systems Using Supercompilation. A Case Study* (APPSEM05); *Towards verification via supercompilation* (COMPSAC 2005)** | **верификация протоколов кэш-когерентности** |
| 2007 | Lisitsa & Nemytykh, *Verification as a Parameterized Testing* (Программирование / Programming and Computer Software) | обобщение метода |

Метод Лисицы–Немытых: система S моделируется программой φS (шаги исполнения как параметр), свойство безопасности — предикатом TP; суперкомпилятор SCP4 специализирует композицию `TP ∘ φS`, и доказательство сводится к синтаксической проверке остатка («не содержит return False»). Проверено **≈ два десятка параметризованных систем**: IEEE Futurebus+, MOESI, MESI, MSI, Synapse N+1, DEC Firefly, Berkeley, Xerox PARC Dragon, сервер-клиентский протокол Германа, алгоритм Java MetaLock, Load Balancing, покрываемость сетей Петри (refal.botik.ru/protocols/). Позже те же эксперименты воспроизведены на других суперкомпиляторах (JScp — Java, PSI'09; и др.), что подтверждает переносимость метода. Термин той же линии — «верификация через промежуточную интерпретацию» (Lisitsa & Nemytykh, arXiv:1708.09002).

**Связь со схемой дяди:** та же механика — специализация интерпретатора (исполнителя системы) по программе; вместо машины Тьюринга — протокол, вместо ускорения — доказательство.

Собственные работы дяди в этой линии: *User Manual on the Supercompiler Scp4* (1999), демо двойной интерпретации (2001–2002), «Turing machine for XSLT» (refal.net/~korlukov/tm), а также теоретическая работа **Janssen, Korlyukov, Van den Bussche, *On the tree-transformation power of XSLT*, Acta Informatica 43 (2007)** — выразительность XSLT как языка преобразований деревьев.

## 2. Направление B — XSLT/XML: та же предметная область, коммерческий контекст

Серверные XSLT-трансформации в вебе 2000–2005 были горячей инженерной темой, и «специализация трансформации под конкретный запрос/данные» применялась всерьёз:

| Год | Работа | Результат |
|---|---|---|
| 2002 | Перевод XSLT→SQL (Fernández, Simeon и др.), виртуальные XML-публикации из БД | XSLT исполняется движком СУБД |
| 2002 | Incorporating XSL Processing into Database Engines | алгебраизация XSL, оптимизация |
| **2004** | **Dong & Bailey, *Optimization of XML Transformations Using Template Specialization* (XTS)** | специализация XSLT-шаблонов по пользовательским запросам; выигрыш на больших XML |
| 2005 | Dong & Bailey, *Optimization of XSLT by Compact Specialization and Combination* | комбинирование специализаций |
| ~2006 | Oracle XML DB: XSLT→XQuery частичным вычислением по схеме XML | индустриальная эксплуатация PE для XSLT |
| — | Zebu: компилятор XSLT→C | снятие слоя интерпретации |
| 1999–2002 | XSLTC (JDK), Saxon и др. | промышленные компиляторы XSLT |

Классификация самих авторов XTS: их метод — «a kind of partial evaluation»; типичные выигрыши ×2–10, максимальные — на очень больших XML.

**Вывод:** «ускоритель XSLT-преобразований» — ниша, где в 2000–2005 уже были и академические решения, и промышленные. Велосипед здесь точно изобретать не нужно; схема дяди (глубокая специализация самого интерпретатора XSLT суперкомпилятором, с DTD-типизацией) — более сильный, но и более дорогой путь к тому же результату.

## 3. Направление C — проекции Футамуры: специализация интерпретаторов как методология

| Год | Работа | Суть |
|---|---|---|
| 2000 | Thibault, Consel, Lawall, Marlet, Muller, *Static and dynamic program compilation by interpreter specialization* (HOSC) | генерация компиляторов из интерпретаторов; **Tempo** (INRIA/IRISA) |
| 2000 | Abramov & Glück, *Combining semantics with non-standard interpreter hierarchies* (FSTTCS) | иерархии интерпретаторов (тема двойной интерпретации) |
| 2000–2002 | Abramov & Glück, *Universal Resolving Algorithm* (MPC'00; SCP 43, 2002) | обращение программ, инверсные интерпретаторы |
| **2002** | **Futamura, Konishi, Glück, *Program transformation system based on generalized partial computation* (New Generation Computing 20)** | сам Футамура, практическая система GPC |
| 2003 | Glück, Kawada, Hashimoto, *Transforming interpreters into inverse interpreters by partial evaluation* (PEPM) | специализация интерпретатора → инверсный интерпретатор |
| **2004** | **Jones, *Transformation by interpreter specialisation* (Science of Computer Programming 52)** | методология: «можно разогнать программу произвольно сильно — предел задаёт лишь качество интерпретатора»; memoising-интерпретатор даёт **асимптотический** выигрыш (экспонента → полином) |
| 2005 | Sørensen & Glück, *A roadmap to metacomputation by supercompilation* (сборник Partial Evaluation, LNCS) | три задачи метавычисления: специализация, композиция, обращение |
| 1996 | Nemytykh, Pinchuk, Turchin, *A Self-Applicable Supercompiler* (LNCS 1110) | база «двойной интерпретации»: 2-я метасистемная трансформация |

**Промышленный след направления C — Tempo (группа Compose, INRIA/IRISA):** DSL-интерпретаторы автоматически превращаются в компиляторы; применено к Sun RPC, BSD packet filter, активным сетям, графике, научным расчётам, языкам GAL и PLAN-P; финансирование Alcatel, Bull, CNET, Thomson; использовался как бэкенд для Java (Harissa) и в системе Cyclone (UPenn). Это прямое подтверждение практической ценности формулы «интерпретатор + специализатор = компилятор».

## 4. Ответ на вопрос «есть ли практическое применение?»

**Да, четыре доказанных применения:**

1. **Верификация параметризованных систем и протоколов** — ≈20 протоколов кэш-когерентности и др. (Лисица–Немытых, 2005+). Самый сильный и воспроизводимый результат.
2. **Ускорение XML/XSLT-трансформаций** — веб-серверы и СУБД (Dong–Bailey 2004–2005, Oracle, XSLT→SQL): ×2–10 и больше, ровно та предметная область, что у дяди.
3. **Генерация компиляторов из интерпретаторов для DSL** — Tempo/INRIA: промышленные кейсы (сети, драйверы, безопасность мобильного кода).
4. **Обращение программ и инверсные интерпретаторы** — URA (Абрамов–Глюк), обратимые вычисления.

**Асимптотические выигрыши — не миф:** Jones (2004) показал перевод экспоненциальной программы в полиномиальную через memoising-интерпретатор; позитивная суперкомпиляция из общего матчера выводит алгоритм Кнута–Морриса–Пратта.

## 5. Где велосипед уже собран (не повторять)

- специализация XSLT-шаблонов/трансформаций — Dong & Bailey (XTS), Zebu, Oracle XSLT→XQuery;
- верификация суперкомпиляцией — Лисица–Немытых (и конкурентная линия: символьный model checking, Delzanno);
- специализация интерпретаторов C/Java — Tempo, C-MIX, Harissa;
- обращение программ — URA (Abramov, Glück, Klimov);
- самосоприменимый суперкомпилятор (2-я проекция) — SCP-3 (Turchin, Nemytykh, 1994–1996) — сделано на уровне модели.

## 6. Где поле свободно (честный gap-анализ)

1. **Самосоприменимый *практический* суперкомпилятор** — SCP-3 самосоприменим как модель; SCP4 — нет. В самой статье дяди (2002) сказано: «The self-applicability of any program transformer is very attractive… Here is a step to solve this task». Полноценная 2-я/3-я проекция Футамуры для промышленного суперкомпилятора — задача открыта и в 2005, и отчасти сейчас.
2. **Суперкомпиляция для современных стеков** — в 2000–2005 линия шла на Haskell/Java (позже Supero, JScp, HipSpec); для современных языков и рантаймов ниша частично свободна.
3. **Композиция специализации с доменными задачами** — та же схема «интерпретатор исполнения + специализация» применима к конфигурационным языкам, политикам, workflow, схемам данных; в 2000–2005 это только намечалось.

## 7. Источники (ключевые)

- Karliukou A., Nemytykh A.P. Supercompilation of Double Interpretation, 2002 — http://www.refal.net/~korlukov/scp2int/Karliukou_Nemytykh.pdf
- Lisitsa A., Nemytykh A.P. Verification of Parameterized Systems Using Supercompilation (APPSEM05), 2005 — ftp://www.botik.ru/pub/local/scp/refal5/appsem_verification2005.ps
- Lisitsa A., Nemytykh A.P. Verification as a Parameterized Testing, Programming and Computer Software 33(1), 2007 — https://doi.org/10.1134/S0361768807010033
- Nemytykh A.P. The Supercompiler SCP4: General Structure, LNCS 2890, 2003
- Jones N.D. Transformation by interpreter specialisation, SCP 52, 2004 — https://doi.org/10.1016/j.scico.2004.03.010
- Thibault S. et al. Static and dynamic program compilation by interpreter specialization, HOSC 13(3), 2000
- Abramov S., Glück R. The universal resolving algorithm and its correctness, SCP 43, 2002 — https://doi.org/10.1016/S0167-6423(02)00023-0
- Futamura Y., Konishi Z., Glück R. Program transformation system based on generalized partial computation, New Generation Computing 20(1), 2002
- Dong J., Bailey J. Optimization of XML Transformations Using Template Specialization, 2004; Optimization of XSLT by Compact Specialization and Combination, 2005
- Glück R., Kawada Y., Hashimoto T. Transforming interpreters into inverse interpreters by partial evaluation, PEPM 2003
- Sørensen M.H., Glück R. A roadmap to metacomputation by supercompilation, 2005 (LNCS)
- Tempo Specializer (INRIA/IRISA, Compose) — http://phoenix.inria.fr/software/past-projects/tempo
- Эксперименты по верификации протоколов — http://refal.botik.ru/protocols/
- Janssen W., Korlyukov A., Van den Bussche J. On the tree-transformation power of XSLT, Acta Informatica 43, 2007
