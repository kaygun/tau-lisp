; Unit test runner. Each imported module registers tests with the shared test module.
(import (run-tests :from test))
(import unit.core unit.collections unit.libraries unit.io unit.errors unit.data)
(run-tests)
