import copy
import importlib.util
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('gate', ROOT / 'tools/lexicon-quality-gate.py')
gate = importlib.util.module_from_spec(spec); spec.loader.exec_module(gate)


class QualityGate(unittest.TestCase):
    def fixture(self):
        return {'cases': [{'category': 'synthetic', 'input': 'fixture' + str(i), 'expected': 'sample' + str(i), 'rank': 1}
                          for i in range(500)], 'summary': {'all_queries_p95_ms': 2.0}}

    def test_equal_pass_requires_development(self):
        a = self.fixture()
        self.assertTrue(gate.assess(a, a, 'pass')['eligible'])
        self.assertFalse(gate.assess(a, a)['eligible'])
        self.assertFalse(gate.assess(a, a, 'fail')['eligible'])

    def test_changed_expected_or_order_rejected(self):
        a = self.fixture(); b = copy.deepcopy(a); b['cases'][1]['expected'] = 'changed'
        self.assertFalse(gate.assess(a, b, 'pass')['eligible'])
        b = copy.deepcopy(a); b['cases'].reverse()
        self.assertFalse(gate.assess(a, b, 'pass')['eligible'])

    def test_accuracy_regression_rejected(self):
        a = self.fixture(); b = copy.deepcopy(a); b['cases'][0]['rank'] = 8
        result = gate.assess(a, b, 'pass')
        self.assertFalse(result['eligible'])
        self.assertIn('overall_top1_regressed', result['reasons'])
        self.assertIn('synthetic_top5_regressed', result['reasons'])

    def test_timing_and_case_minimum(self):
        a = self.fixture(); b = copy.deepcopy(a); b['summary']['all_queries_p95_ms'] = 9
        self.assertIn('engine_p95_budget_exceeded', gate.assess(a, b, 'pass')['reasons'])
        b['summary'] = {}
        self.assertIn('full_query_timing_unavailable', gate.assess(a, b, 'pass')['reasons'])
        a['cases'] = a['cases'][:10]
        self.assertIn('insufficient_independent_cases', gate.assess(a, a, 'pass')['reasons'])


if __name__ == '__main__': unittest.main()
