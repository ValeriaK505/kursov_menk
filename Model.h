// Иерархическая модель оценки качества ПС по ГОСТ 28195-99
#pragma once
#include <string>
#include <vector>
#include <map>
#include <random>
#include "Data.h"

// Базовый класс любого показателя качества
class Indicator {
public:
    std::wstring code, name;
    double value  = 0;   // абсолютный показатель оцениваемого ПС
    double base   = 0;   // базовое (эталонное) значение
    double weight = 0;   // весовой коэффициент
    Indicator(const std::wstring& c, const std::wstring& n) : code(c), name(n) {}
    virtual ~Indicator() {}
    virtual double relative() const { return base > 0 ? value / base : 0; }
    bool passed() const { return relative() >= 1.0 - 1e-9; }
};

// Оценочный элемент (4-й уровень)
class Element : public Indicator {
public:
    using Indicator::Indicator;
};

// Метрика (3-й уровень): среднее по оценочным элементам, формула (3)
class Metric : public Indicator {
public:
    using Indicator::Indicator;
    std::vector<Element> elements;
    void calculate() {
        double sum = 0;
        for (const Element& e : elements) sum += e.value;
        value = elements.empty() ? 0 : sum / elements.size();
    }
};

// Критерий (2-й уровень): взвешенное среднее метрик, формулы (4), (5)
class Criterion : public Indicator {
public:
    using Indicator::Indicator;
    std::vector<Metric> metrics;
    void calculate() {
        double sum = 0, weights = 0;
        for (Metric& m : metrics) {
            m.calculate();
            sum += m.value * m.weight;
            weights += m.weight;
        }
        value = weights > 0 ? sum / weights : 0;
    }
};

// Фактор (1-й уровень), формула (6)
class Factor : public Indicator {
    double k = 0;
public:
    using Indicator::Indicator;
    std::vector<Criterion> criteria;
    double relative() const override { return k; }
    void calculate() {
        double p = 0, b = 0, r = 0, weights = 0;
        for (Criterion& c : criteria) {
            c.calculate();
            p += c.value * c.weight;
            b += c.base * c.weight;
            r += c.relative() * c.weight;
            weights += c.weight;
        }
        value = p / weights;
        base  = b / weights;
        k     = r / weights;
    }
};

// Модель качества: строит дерево показателей для подкласса и фазы ЖЦ
class QualityModel {
    std::map<std::wstring, double> scores;   // сгенерированные оценки элементов

    // вес из таблиц стандарта; подкласс 509 (индекс 11) - равные веса
    static double pick(const Values& v, int subclass) { return subclass < 11 ? v[subclass] : 1.0; }

    static double baseValue(const Values& v, int subclass) {
        if (subclass < 11) return v[subclass];
        double sum = 0; int n = 0;           // 509: среднее по остальным подклассам
        for (double x : v) if (x > 0) { sum += x; n++; }
        return sum / n;
    }

public:
    std::vector<Factor> factors;

    explicit QualityModel(unsigned seed) { generate(seed); }

    // случайные значения оцениваемого ПС в диапазоне 0,50 ... 1,00
    void generate(unsigned seed) {
        std::mt19937 rng(seed);
        for (const ElementData& e : ELEMENTS)
            scores[e.code] = (50 + rng() % 51) / 100.0;
    }

    void build(int subclass, int phase) {
        const int bit = 1 << phase;
        factors.clear();
        for (int f = 0; f < 6; f++) {
            Factor factor(std::to_wstring(f + 1), FACTOR_NAMES[f]);
            for (const CriterionData& cd : CRITERIA) {
                if (cd.factor != f) continue;
                Criterion crit(cd.code, cd.name);
                crit.base = baseValue(cd.base, subclass);
                for (const CriterionWeight& w : CRITERION_WEIGHTS)
                    if (crit.code == w.code && (w.phases & bit)) crit.weight = pick(w.weight, subclass);
                if (crit.base <= 0 || crit.weight <= 0) continue;

                for (const MetricData& md : METRICS) {
                    if (crit.code != md.criterion) continue;
                    Metric metric(md.code, md.name);
                    metric.base = crit.base;
                    for (const MetricWeight& w : METRIC_WEIGHTS)
                        if (crit.code == w.criterion && metric.code == w.code && (w.phases & bit))
                            metric.weight = pick(w.weight, subclass);
                    if (metric.weight <= 0) continue;

                    for (const ElementData& ed : ELEMENTS) {
                        if (metric.code != std::wstring(ed.code).substr(0, 3)) continue;
                        Element el(ed.code, ed.name);
                        el.value = scores[el.code];
                        el.base = crit.base;
                        metric.elements.push_back(el);
                    }
                    crit.metrics.push_back(metric);
                }
                if (!crit.metrics.empty()) factor.criteria.push_back(crit);
            }
            if (!factor.criteria.empty()) {
                factor.calculate();
                factors.push_back(factor);
            }
        }
    }

    // справочная общая оценка: среднее относительных показателей факторов
    double total() const {
        double sum = 0;
        for (const Factor& f : factors) sum += f.relative();
        return factors.empty() ? 0 : sum / factors.size();
    }
};
