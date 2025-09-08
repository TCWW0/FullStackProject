#pragma once

//作用：使用CRTP来实现单例，所有继承该类的可以实现单例，就类似于boost中的noncopyable
//注意这里使用智能指针和不使用智能指针给其带来的影响，单例本身其实不是很需要智能指针
template <typename T>
class Singleton
{
public:
	static T& GetInstance() {
		static T instance;
		return instance;
	}
	~Singleton() = default;

protected:
	Singleton() = default;
	Singleton(const Singleton&) = delete;
	void operator= (const Singleton&) = delete;
};