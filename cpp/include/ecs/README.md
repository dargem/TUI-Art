# compecs

A compile time, header only ECS (entity component system) for C++23. A manager is templated with
Tables, queries and resource making it fixed at compile time. This allows for a lot of compile
time calculations, which tables a query runs over and where an entity gets placed is found at
compile time for. Additionally many bugs become compile time errors rather than popping up at
runtime.

## Example

```cpp
#include <cstdio>

#include "ecs/manager/manager.hpp"
#include "ecs/simd/float_vec.hpp"

using namespace compecs;

// Components
struct Pos : BasicComponent<Pos, float> {
    using BasicComponent::BasicComponent;
};
struct Vel : BasicComponent<Vel, float> {
    using BasicComponent::BasicComponent;
};
struct Name {
    using component_tag = void;
    const char* text{};
};

// Resources
struct Time {
    float dt{};
};

// Tables
using Moving = ArchetypeTable<Pos, Vel>;
using Named = ArchetypeTable<Pos, Name>;
using Tables = TypePack<Moving, Named>;
using Cmds = Commands<Tables>;

// Queries
struct SpawnOne {
    void operator()(Cmds& commands) const { commands.push_entity(Pos{0.0f}, Vel{1.0f}); }
};

struct Integrate {  // SIMD, a whole register of entities per call
    template <typename S>
    static void operator()(Lanes<Pos, S>& pos, const Lanes<Vel, S>& vel, const Time& time) {
        pos += vel * FloatVec<S>::splat(time.dt);
    }
};

struct DespawnFar {
    void operator()(const Pos& pos, Entity entity, Cmds& commands) const {
        if (pos > 10.0f) {
            commands.erase_entity(entity);
        }
    }
};

struct Print {
    void operator()(const Pos& pos, const Name& name) const {
        std::printf("%s at %.1f\n", name.text, static_cast<float>(pos));
    }
};

using World = Manager<Tables,
                      TypePack<Stage<SpawnOne>,                // spawned entities exist after this
                               Stage<Integrate, DespawnFar>,   // erased at the end of this stage
                               Stage<Print>>,
                      TypePack<Time>>;

int main() {
    Time time{0.5f};
    World world{time};
    world.push_entity(Name{"sign"}, Pos{3.0f});  // components in any order
    world.execute();
}
```

## Components

A component is any type with a `component_tag` member type. It stays a plain aggregate, so
`Name{"sign"}` works, and it's only comparable if it defaults its own `operator==`:

```cpp
struct Name {
    using component_tag = void;
    const char* text{};
    bool operator==(const Name&) const = default;  // only if it needs comparing
};
```

`BasicComponent<Tag, T>` wraps a single value, converts to and from it, compares with it, and
already has the tag. A table can't hold two components of the same type, so `X` and `Y` both
wrapping `float` are what keeps them apart.

## Tables

`ArchetypeTable<Cs...>` stores every entity made of exactly those components, one aligned column per
component (structure of arrays). Erasing swaps the last entity into the gap, so columns stay dense.

An entity is referred to by an `EntityHandle<Table>`: an ID plus a validity counter. The counter
changes when the entity is erased, so a handle to an erased entity stays invalid even after its ID
is reused.

## Manager

`Manager<TypePack<Tables...>, Queries, TypePack<Resources...>>` owns the tables, holds references to
the resources, and runs the queries.

- `push_entity(components...)` adds to the one table whose components are exactly those given, in
  any order. No matching table, or more than one, doesn't compile.
- `erase_entity(handle)`, `is_valid(handle)` and `get<C>(handle)` work on any of its tables'
  handles. A reference from `get` lasts until the next add or erase.
- `execute()` runs every stage.

A manager can't be copied, since its `Commands` refer to its own tables.

## Queries

A query is a default constructible type with a call operator, e.g. a struct or a captureless
lambda's type. A fresh one is made each time it runs, so state belongs in resources. Its
parameters are, in order:

1. **Components** it reads or writes, taken by `const&` or `&`.
2. Optionally **`Entity`**, the entity being visited (see [Commands](#commands)).
3. **Resources**: anything that isn't a component, given to the manager when it's built, plus the
   manager's own `Commands` and `Lookup`.

The manager runs a query once for each entity in every table holding all its components. A query
taking no components only touches resources, so it runs once per `execute`. Within a stage, those
must be listed before queries that take components.

### Required and Excluded

A query struct can narrow the tables it runs over beyond the components it takes. `Required` lists
components an entity must also have, and `Excluded` lists ones it must not have:

```cpp
struct MoveUnfrozen {
    using Required = TypePack<Moving>;  // a tag, needed but not read
    using Excluded = TypePack<Frozen>;
    void operator()(Pos& pos, const Vel& vel);
};
```

Either can be left out. Both must hold only components. A query can't list a component it already
takes in `Required`, or put one in `Excluded` that it takes or requires. A query that takes no
components runs once rather than per entity, so it can't declare either. Lane queries declare them
the same way.

### SIMD lane queries

A query whose `operator()` is templated on the instruction set is run over whole registers of
entities at a time, then one at a time for any left over. It can be a class or a lambda like
`[]<typename S>(Lanes<Pos, S>& pos) { ... }`. It takes its components as `Lanes<C, S>`, first,
and lanes it takes by non `const` reference are written back. Lane components must be a single
`float`, `int32_t` or `uint32_t`, as a `BasicComponent` of one of those is. A table can still hold
other components alongside them.

The instruction set comes from the build. See `SIMD_MODE` in `cpp/CMakeLists.txt`.

## Stages

Queries are grouped into stages, which run in order. Each stage's queries also run in order, and
each query finishes over every table before the next starts:

```cpp
TypePack<Stage<Spawn>, Stage<Move, Collide>, Stage<Clear, Draw>>
```

At the end of each stage, the entities queued through `Commands` are added and erased, so the next
stage sees them. A plain list of queries with no `Stage` is one stage. A mix of the two doesn't
compile.

## Commands

Adding or erasing an entity mid query could move the components being iterated, so queries
queue changes instead. Any query can take `Commands<TypePack<Tables...>>&`, matching the manager's
tables, so it's worth aliasing next to them as above.

- `push_entity(components...)` queues an entity for its matching table, with the same compile time
  check as the manager's. The ID is reserved straight away, so it returns a handle, which becomes
  valid at the end of the stage.
- `erase_entity(handle)` or `erase_entity(entity)` queues an erasure. At the end of the stage,
  queued additions are applied before erasures, so an entity can be added and erased in the same
  stage. Erasing something already gone does nothing.

A query that takes `Entity` is given the entity it's visiting, between its components and
resources. Unlike `EntityHandle<Table>`, an `Entity` records the table by its position, so one query
can run over several tables and still erase what it visits. Lane queries can't take one.

## Lookup

A query only sees the components of the entity it's visiting. To read another entity, such as the
branch a house sits on, it takes `const Lookup<TypePack<Tables...>>&`, matching the manager's
tables like `Commands` does:

```cpp
using Look = Lookup<Tables>;

struct Parent {
    using component_tag = void;
    Entity entity{};
};

struct Follow {
    void operator()(Pos& pos, const Parent& parent, const Look& lookup) const {
        if (lookup.is_valid(parent.entity)) {
            pos = lookup.get<Pos>(parent.entity);
        }
    }
};
```

- `get<C>(handle)` and `is_valid(handle)` take an `EntityHandle<Table>`. `get` doesn't compile if
  that table has no `C`.
- `get<C>(entity)` and `is_valid(entity)` take an `Entity`, whose table is only known at runtime.
  `get` compiles if any table has `C` and asserts that the entity's table does. A null `Entity`, or
  one whose table index is out of range, is invalid.
- `get` asserts the entity is valid, so check `is_valid` first if it might have been erased. An
  entity queued through `Commands` isn't valid until the end of its stage.

It's read only. Tables don't change until the end of a stage, so its references stay good for the
whole query. Lane queries can take it too, but a lane query stores its lanes back only after
its `operator()` returns, so reading an entity in the batch being run gives its values from before.
