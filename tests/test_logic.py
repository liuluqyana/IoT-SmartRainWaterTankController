import unittest
from app import app, calc_level, decide_valves, state, lock

class SmartTankTests(unittest.TestCase):
    def setUp(self):
        self.client = app.test_client()
        with lock:
            state.update({"mode":0,"m1":0,"m2":0,"full1":False,"full2":False,"data":{},"updated":0.0})

    def test_decisions(self):
        self.assertEqual(decide_valves(0,0,0,False,False),(1,0))
        self.assertEqual(decide_valves(0,0,0,True,False),(0,1))
        self.assertEqual(decide_valves(0,0,0,True,True),(0,0))
        self.assertEqual(decide_valves(1,1,1,False,False),(0,0))

    def test_invalid_sensor(self):
        self.assertIsNone(calc_level(269))
        r=self.client.post('/api/data',json={'d1':10,'d2':269})
        self.assertEqual(r.status_code,200)
        self.assertEqual(r.get_json(),{'valve1':0,'valve2':0})

    def test_auto_http(self):
        r=self.client.post('/api/data',json={'d1':10,'d2':10})
        self.assertEqual(r.status_code,200)
        self.assertEqual(r.get_json(),{'valve1':1,'valve2':0})

    def test_page_and_assets(self):
        r=self.client.get('/')
        self.assertEqual(r.status_code,200)
        text=r.get_data(as_text=True)
        self.assertIn('/static/style.css',text)
        self.assertIn('/static/script.js',text)
        self.assertEqual(self.client.get('/static/style.css').status_code,200)
        self.assertEqual(self.client.get('/static/script.js').status_code,200)

if __name__=='__main__':
    unittest.main()
