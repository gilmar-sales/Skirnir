# Lifetimes

Skirnir supports three service lifetimes, inspired by Microsoft.Extensions.DependencyInjection:

| Lifetime  | Description                                                                                              |
|-----------|----------------------------------------------------------------------------------------------------------|
| Singleton | Single instance per application.                                                                         |
| Scoped    | One instance per scope, reused within that scope.                                                        |
| Transient | New instance created each time the service is requested.                                                 |

## Singleton

A singleton service is created once and shared across the entire application:

```cpp
serviceCollection.AddSingleton<MySingleton>();
```

## Scoped

Scoped services are created once per scope. Create a scope using `CreateServiceScope()`:

```cpp
auto scope = serviceProvider->CreateServiceScope();
auto scopedService = scope->GetServiceProvider()->GetService<MyScoped>();
```

## Transient

A new instance is created each time the service is requested:

```cpp
serviceCollection.AddTransient<MyTransient>();
```

## Choosing a Lifetime

- Use **Singleton** for stateless services or services that are expensive to create
- Use **Scoped** for services that should maintain state within a single request/scope
- Use **Transient** for lightweight, stateless services
## Thread Safety

Resolution is safe to call from multiple threads at the same time:

- **Singleton** and **keyed singleton** instances are constructed exactly once,
  even when several threads request them for the first time.
- **Scoped** instances are constructed once per scope. Threads that share a
  scope see the same instance.
- Hits on already-constructed singleton and scoped services take no lock.
  Threads resolving the same singleton still contend on its reference count.
- Keyed services take a shared lock on each resolution.
- A circular dependency throws `std::runtime_error`, whether it goes through a
  constructor parameter, `std::vector`, `std::optional`, `Keyed` or a custom
  factory. A factory must not resolve its own registration again on the same
  thread and provider, even if the recursion would end.

Registration (`Add*` after the provider is built) and `Remove` must not run
concurrently with resolution. Register all services before resolving from
other threads.
